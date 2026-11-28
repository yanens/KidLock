// Audio policy tests against a recording mock backend. No audio device is opened and no
// sound is played: the real XAudio2 backend is never constructed here.
#include "../../src/app/audio/audio.h"
#include <iostream>
using namespace kidlock;
using namespace kidlock::audio;
namespace {
int failures=0;
void Check(bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } }
struct Harness {
    std::shared_ptr<MockBackend::Log> log=std::make_shared<MockBackend::Log>();
    unsigned created=0;
    AudioEngine::Factory Factory() {
        return [this] { ++created; return std::make_unique<MockBackend>(log); };
    }
};
}
int main() {
    // Defaults: disabled, 20 percent, not muted.
    const AudioSettings defaults;
    Check(!defaults.enabled && defaults.volume==defaultVolume && defaultVolume==20 && !defaults.muted && !defaults.Audible(),
        "audio is off by default at 20 percent");
    Check(ClampVolume(250)==100,"volume clamps");
    // Synthesis: short, deterministic, peak-limited, click-free edges.
    for (unsigned i=0;i<soundCount;++i) {
        const auto id=static_cast<SoundId>(i);
        const auto a=Synthesize(id),b=Synthesize(id);
        Check(!a.empty() && a.size()<=sampleRate*4/10,"effects are at most 400 ms");
        Check(a==b,"synthesis is deterministic");
        float peak=0; for (float s:a) peak=std::max(peak,std::fabs(s));
        Check(peak<=synthPeak+1e-6f && peak>0.3f,"effects are normalized below the synthesis peak");
        Check(std::fabs(a.front())<0.01f && std::fabs(a.back())<0.02f,"effects start and end quietly");
        const auto pcm=ToPcm(a);
        Check(pcm.size()==a.size(),"PCM conversion keeps length");
    }
    // Mixing bound: the maximum number of voices at full volume never clips.
    Check(SoundPolicy::WorstCasePeak(100)<=0.5f+1e-6f && SoundPolicy::Gain(0)==0,"mixing never clips");
    {   // Disabled, muted or zero volume: no backend is ever created.
        for (AudioSettings s:{AudioSettings{false,50,false},AudioSettings{true,50,true},AudioSettings{true,0,false}}) {
            Harness h; AudioEngine engine(s,h.Factory());
            Check(!engine.Request(SoundId::Pop,1000),"inaudible settings reject requests");
            engine.Pump();
            Check(h.created==0 && !engine.active(),"no device while inaudible");
        }
    }
    {   // Lazy start: the backend appears only when a sound is actually pumped.
        Harness h; AudioEngine engine(AudioSettings{true,40,false},h.Factory());
        Check(h.created==0,"construction opens nothing");
        Check(engine.Request(SoundId::Chime,1000) && h.created==0,"queueing opens nothing");
        engine.Pump();
        Check(h.created==1 && h.log->starts==1 && h.log->plays==1,"first pump starts the backend once");
        Check(std::fabs(h.log->lastGain-SoundPolicy::Gain(40))<1e-6f,"volume is applied as relative gain");
        // Rate limiting per sound.
        Check(!engine.Request(SoundId::Chime,1100),"chime within its interval is rate limited");
        Check(engine.Request(SoundId::Chime,1000+SoundPolicy::minIntervalMs[2]),"chime after its interval plays");
        Check(engine.Request(SoundId::Pop,1100),"different sounds have independent limits");
        Check(engine.stats().rateLimited==1,"rate limiting is counted");
        engine.Pump();
        // Bounded queue.
        uint64_t t=100000;
        for (int i=0;i<40;++i) { engine.Request(static_cast<SoundId>(i%soundCount),t); t+=1000; }
        Check(engine.queued()==SoundPolicy::queueLimit && engine.stats().dropped>0,"queue is bounded");
        // Voice limit: with every voice busy, sounds are dropped rather than delayed.
        h.log->busy=SoundPolicy::voiceLimit;
        const auto plays=h.log->plays;
        engine.Pump();
        Check(h.log->plays==plays && engine.queued()==0,"busy voices drop sounds instead of queueing latency");
        h.log->busy=0;
        // Cancel clears queued sounds and stops voices immediately (session end, menu, rest).
        engine.Request(SoundId::Bubble,t+5000);
        engine.Cancel();
        Check(engine.queued()==0 && h.log->stops>=1 && engine.stats().cancelled>=1,"cancel stops everything");
        // Device loss: the backend is released and never retried in this session.
        h.log->failNow=true;
        engine.Request(SoundId::Pop,t+10000); engine.Pump();
        Check(engine.stats().deviceLost && !engine.active(),"device loss releases the backend");
        Check(!engine.Request(SoundId::Pop,t+20000) && h.created==1,"no retry after device loss");
    }
    {   // Initialization failure is handled once and never retried.
        Harness h; h.log->failStart=true;
        AudioEngine engine(AudioSettings{true,20,false},h.Factory());
        engine.Request(SoundId::Pop,1000); engine.Pump();
        Check(engine.stats().initFailed && !engine.active() && h.created==1,"initialization failure is graceful");
        Check(!engine.Request(SoundId::Pop,5000),"no retry after initialization failure");
        engine.Pump(); Check(h.created==1,"failed backend is not recreated");
    }
    {   // A factory returning nothing (no audio available) is graceful.
        AudioEngine engine(AudioSettings{true,20,false},[] { return std::unique_ptr<Backend>(); });
        engine.Request(SoundId::Click,1000); engine.Pump();
        Check(engine.stats().initFailed,"missing backend is graceful");
    }
    {   // P3 lifecycle: many session-length engines start, play, lose the device mid-session
        // or shut down; every backend is created once per engine and released with it.
        Harness h;
        unsigned lost=0;
        for (unsigned round=0;round<500;++round) {
            h.log->failNow=false;
            AudioEngine engine(AudioSettings{true,20+round%80,round%7==0},h.Factory());
            for (unsigned i=0;i<6;++i) { engine.Request(static_cast<SoundId>(i%soundCount),1000+round*10000+i*400); engine.Pump(); }
            if (round%5==0) { h.log->failNow=true; engine.Request(SoundId::Pop,round*10000+9000); engine.Pump(); lost+=engine.stats().deviceLost; }
            Check(engine.queued()==0,"queue drained every round");
            if (round%7==0) Check(!engine.active(),"muted engine never opens a backend");
        }
        const unsigned audible=500-(500+6)/7;   // rounds that were not muted
        Check(h.created==audible,"exactly one backend per audible engine");
        Check(h.log.use_count()==1,"mock log shared only by the harness after shutdown");
        Check(lost>0,"device loss exercised");
    }
    if (failures) std::cerr<<failures<<" audio checks failed\n";
    return failures?1:0;
}
