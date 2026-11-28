#include "../../src/app/rendering/frame_pacer.h"
#include <iostream>
int main() {
    kidlock::FramePacer pacer;
    int failures=0;
    auto check=[&](bool value) { if (!value) ++failures; };
    check(pacer.Due(0));
    pacer.Presented(0);
    check(!pacer.Due(10000000));
    check(pacer.WaitNanoseconds(10000000,true)==kidlock::FramePacer::interval-10000000);
    check(pacer.Due(kidlock::FramePacer::interval));
    check(pacer.WaitNanoseconds(kidlock::FramePacer::interval,true)>0);
    check(pacer.WaitNanoseconds(0,false)==100000000);
    pacer.Presented(kidlock::FramePacer::interval+5000000);
    check(pacer.Due(2*kidlock::FramePacer::interval));
    pacer.Presented(1000000000);
    check(!pacer.Due(1000000001));
    check(pacer.Due(1000000000+kidlock::FramePacer::interval));
    // Frame-rate classes: active ~30 FPS, ambient ~8 FPS, static when not playing.
    check(kidlock::ChooseFrameRate(false,true)==kidlock::FrameRate::Static);
    check(kidlock::ChooseFrameRate(true,false)==kidlock::FrameRate::Ambient);
    check(kidlock::ChooseFrameRate(true,true)==kidlock::FrameRate::Active);
    kidlock::FramePacer ambient; ambient.Rate(kidlock::FrameRate::Ambient);
    check(ambient.current()==kidlock::FramePacer::ambientInterval);
    ambient.Presented(0);
    check(!ambient.Due(kidlock::FramePacer::activeInterval) && ambient.Due(kidlock::FramePacer::ambientInterval));
    ambient.Rate(kidlock::FrameRate::Active);
    check(ambient.current()==kidlock::FramePacer::activeInterval && ambient.Due(1));
    check(kidlock::FramePacer::ambientInterval>=1000000000LL/10 && kidlock::FramePacer::ambientInterval<=1000000000LL/5);
    if (failures) std::cerr<<failures<<" frame scheduling checks failed\n";
    return failures?1:0;
}