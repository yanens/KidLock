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
    static_assert(soundCount==21 && firstInstrumentSound==5 && instrumentSoundCount==16);
    static_assert(SoundPolicy::minIntervalMs.size()==soundCount);
    for (unsigned i=firstInstrumentSound;i<soundCount;++i)
        Check(SoundPolicy::minIntervalMs[i]>=60 && SoundPolicy::minIntervalMs[i]<=90,"instrument intervals are 60-90 ms");
    {   // Instrument notes differ from each other (distinct synthesis, not one shared buffer).
        Check(Synthesize(SoundId::PianoC5)!=Synthesize(SoundId::PianoD5) &&
            Synthesize(SoundId::GuitarG4)!=Synthesize(SoundId::GuitarA4) &&
            Synthesize(SoundId::DrumKick)!=Synthesize(SoundId::DrumBongo),"instrument notes are distinct");
    }
    {   // Random instrument picker: deterministic, in range, never the same note twice in a row.
        RandomInstrument a(1234),b(1234);
        std::array<unsigned,soundCount> seen{};
        unsigned previous=soundCount;
        for (int i=0;i<2000;++i) {
            const auto id=a.Next(); const auto index=static_cast<unsigned>(id);
            Check(id==b.Next(),"picker is deterministic for one seed");
            Check(IsInstrument(id) && index>=firstInstrumentSound && index<soundCount,"picker stays in the instrument range");
            Check(index!=previous,"picker never repeats the previous note");
            previous=index; ++seen[index];
        }
        for (unsigned i=firstInstrumentSound;i<soundCount;++i) Check(seen[i]>0,"every instrument note is reachable");
        for (unsigned i=0;i<firstInstrumentSound;++i) Check(seen[i]==0,"legacy cues are never picked");
    }
    {   // Volume keys: 10 percent steps, clamped to 0..100; a raise makes sound audible.
        static_assert(volumeStep==10);
        AudioSettings s{true,20,false};
        Check(AdjustVolume(s,1).volume==30 && AdjustVolume(s,-1).volume==10,"one step is 10 percent");
        Check(AdjustVolume(s,-5).volume==0 && !AdjustVolume(s,-5).Audible(),"lowering clamps at 0");
        Check(AdjustVolume(AudioSettings{true,95,false},1).volume==100 && AdjustVolume(s,20).volume==100,"raising clamps at 100");
        const auto enabled=AdjustVolume(AudioSettings{false,20,false},1);
        Check(enabled.enabled && enabled.volume==30 && enabled.Audible(),"a raise enables sound");
        const auto unmuted=AdjustVolume(AudioSettings{true,40,true},1);
        Check(!unmuted.muted && unmuted.volume==50,"a raise clears mute");
        const auto fromZero=AdjustVolume(AudioSettings{false,0,true},1);
        Check(fromZero.Audible() && fromZero.volume==10,"a raise from zero gives at least one step");
        const auto lowered=AdjustVolume(AudioSettings{false,20,true},-1);
        Check(!lowered.enabled && lowered.muted && lowered.volume==10,"a lowering never enables or unmutes");
        Check(AdjustVolume(s,0).volume==20,"no step keeps the volume");
        Harness h; AudioEngine engine(AudioSettings{false,0,false},h.Factory());
        Check(!engine.Request(SoundId::PianoC5,1000),"disabled engine is silent");
        const auto after=engine.AdjustVolume(1);
        Check(after.Audible() && engine.settings().volume==10 && h.created==0,"engine raise enables without opening a device");
        Check(engine.Request(SoundId::PianoC5,1000),"raised engine accepts a note");
        engine.Pump();
        Check(h.created==1 && h.log->plays==1 && h.log->lastGain==SoundPolicy::Gain(10),"note plays at the new gain");
        engine.AdjustVolume(-1);
        Check(!engine.settings().Audible() && !engine.Request(SoundId::PianoD5,5000),"lowered to zero is silent");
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
