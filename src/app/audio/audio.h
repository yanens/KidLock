#pragma once
#include <windows.h>
#include <xaudio2.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include "../scenes/interaction.h"

namespace kidlock::audio {
// Optional, lightweight sound effects for KidLock.exe only. InputHost never loads audio.
// Disabled by default; nothing is created, loaded or started while it is disabled. Sounds
// are short, original and synthesized at run time (no assets, no background music).
// Volume is a relative gain applied by KidLock, not a hearing-safety guarantee: the device
// and system volume still decide the final loudness.
struct AudioSettings {
    bool enabled=false;
    unsigned volume=20;     // percent of KidLock's own maximum gain
    bool muted=false;
    bool Audible() const noexcept { return enabled && !muted && volume>0; }
};
constexpr unsigned defaultVolume=20,maxVolume=100;
constexpr unsigned ClampVolume(unsigned volume) noexcept { return volume>maxVolume?maxVolume:volume; }
// Ctrl + Shift + Up / Down step. A raise always makes sound audible again: it enables
// sound, clears mute and lifts 0 to at least one step. A lowering never enables sound.
constexpr unsigned volumeStep=10;
constexpr AudioSettings AdjustVolume(AudioSettings settings,int deltaSteps) noexcept {
    if (!deltaSteps) return settings;
    const long long value=static_cast<long long>(ClampVolume(settings.volume))+
        static_cast<long long>(deltaSteps)*static_cast<long long>(volumeStep);
    settings.volume=static_cast<unsigned>(value<0?0:(value>maxVolume?maxVolume:value));
    if (deltaSteps>0) {
        settings.enabled=true; settings.muted=false;
        if (settings.volume<volumeStep) settings.volume=volumeStep;
    }
    return settings;
}
constexpr unsigned sampleRate=22050;
constexpr float synthPeak=0.5f;            // every synthesized buffer peaks at or below this

// Deterministic instrument notes: short, original and synthesized from simple models
// (additive harmonics, Karplus-Strong plucks, pitch-swept drums). No samples or assets.
namespace instrument {
constexpr float twoPi=6.2831853f;
struct Note { float seconds,frequency; };
constexpr Note Describe(SoundId id) noexcept {
    switch (id) {
    case SoundId::PianoC5: return {0.34f,523.25f};
    case SoundId::PianoD5: return {0.34f,587.33f};
    case SoundId::PianoE5: return {0.34f,659.25f};
    case SoundId::PianoG5: return {0.34f,783.99f};
    case SoundId::GuitarG4: return {0.36f,392.00f};
    case SoundId::GuitarA4: return {0.36f,440.00f};
    case SoundId::GuitarC5: return {0.36f,523.25f};
    case SoundId::GuitarD5: return {0.36f,587.33f};
    case SoundId::DrumKick: return {0.22f,170.0f};
    case SoundId::DrumBongo: return {0.18f,310.0f};
    case SoundId::DrumWoodblock: return {0.10f,760.0f};
    case SoundId::XylophoneC5: return {0.24f,523.25f};
    case SoundId::XylophoneE5: return {0.24f,659.25f};
    case SoundId::XylophoneA5: return {0.24f,880.0f};
    case SoundId::MusicBoxG5: return {0.38f,783.99f};
    case SoundId::MusicBoxC6: return {0.38f,1046.50f};
    default: return {0.1f,440.0f};
    }
}
// Plucked string: a noise-filled delay line with an averaging low-pass (Karplus-Strong),
// seeded per sound so every run produces identical samples.
inline void Pluck(std::vector<float>& out,float frequency,unsigned rate,uint32_t seed) {
    const size_t period=std::max<size_t>(2,static_cast<size_t>(static_cast<float>(rate)/frequency+0.5f));
    std::vector<float> line(period);
    uint32_t state=seed;
    for (auto& value:line) {
        state=state*1664525u+1013904223u;
        value=static_cast<float>((state>>9)&0x3FFF)/8191.5f-1.0f;
    }
    // A gentle first pass removes the harshest high frequencies of the raw noise.
    for (size_t i=0;i<period;++i) line[i]=0.5f*(line[i]+line[(i+1)%period]);
    size_t index=0;
    for (auto& sample:out) {
        const float current=line[index],next=line[(index+1)%period];
        sample=current;
        line[index]=0.996f*0.5f*(current+next);
        index=(index+1)%period;
    }
}
inline void Render(SoundId id,std::vector<float>& out,unsigned rate) {
    const auto note=Describe(id);
    const float seconds=note.seconds,f=note.frequency;
    double phase=0,phase2=0,phase3=0;
    if (id>=SoundId::GuitarG4 && id<=SoundId::GuitarD5) {
        Pluck(out,f,rate,0x9E3779B9u^(static_cast<uint32_t>(id)*2654435761u));
        for (size_t i=0;i<out.size();++i) {
            const float p=static_cast<float>(i)/static_cast<float>(out.size());
            out[i]*=std::exp(-p*2.2f);
        }
        return;
    }
    for (size_t i=0;i<out.size();++i) {
        const float t=static_cast<float>(i)/static_cast<float>(rate),p=t/seconds;
        float value=0;
        switch (id) {
        case SoundId::DrumKick: {
            const float sweep=62.0f+(f-62.0f)*std::exp(-t*28.0f);
            phase+=twoPi*sweep/rate;
            value=std::sin(static_cast<float>(phase))*std::exp(-p*4.5f);
            break;
        }
        case SoundId::DrumBongo: {
            const float sweep=230.0f+(f-230.0f)*std::exp(-t*40.0f);
            phase+=twoPi*sweep/rate; phase2+=twoPi*sweep*1.52/rate;
            value=(std::sin(static_cast<float>(phase))+0.35f*std::sin(static_cast<float>(phase2)))*std::exp(-p*5.5f);
            break;
        }
        case SoundId::DrumWoodblock:
            phase+=twoPi*f/rate; phase2+=twoPi*1180.0/rate;
            value=(std::sin(static_cast<float>(phase))+0.6f*std::sin(static_cast<float>(phase2)))*std::exp(-p*7.0f);
            break;
        case SoundId::XylophoneC5: case SoundId::XylophoneE5: case SoundId::XylophoneA5:
            phase+=twoPi*f/rate; phase2+=twoPi*f*3.98/rate;
            value=std::sin(static_cast<float>(phase))*std::exp(-p*5.0f)+
                0.28f*std::sin(static_cast<float>(phase2))*std::exp(-p*12.0f);
            break;
        case SoundId::MusicBoxG5: case SoundId::MusicBoxC6:
            phase+=twoPi*f/rate; phase2+=twoPi*f*2.0/rate; phase3+=twoPi*f*3.0/rate;
            value=(std::sin(static_cast<float>(phase))+0.32f*std::sin(static_cast<float>(phase2))*std::exp(-p*3.0f)+
                0.12f*std::sin(static_cast<float>(phase3))*std::exp(-p*6.0f))*std::exp(-p*3.2f);
            break;
        default: {   // piano: decaying harmonics plus a short hammer transient
            phase+=twoPi*f/rate; phase2+=twoPi*f*2.0/rate; phase3+=twoPi*f*3.0/rate;
            const float body=std::sin(static_cast<float>(phase))+0.42f*std::sin(static_cast<float>(phase2))*std::exp(-p*2.0f)+
                0.18f*std::sin(static_cast<float>(phase3))*std::exp(-p*4.0f);
            const float hammer=t<0.012f?std::sin(static_cast<float>(phase3)*1.7f)*(1.0f-t/0.012f)*0.35f:0.0f;
            value=(body+hammer)*std::exp(-p*3.4f);
            break;
        }
        }
        out[i]=value;
    }
}
}

// Deterministic synthesis of every sound. Each has a soft attack and release so no
// buffer starts or ends with a click, and is normalized to synthPeak.
inline std::vector<float> Synthesize(SoundId id,unsigned rate=sampleRate) {
    constexpr float twoPi=6.2831853f;
    float seconds=0.1f;
    if (IsInstrument(id)) seconds=instrument::Describe(id).seconds;
    switch (id) {
    case SoundId::Pop: seconds=0.09f; break;
    case SoundId::Bubble: seconds=0.14f; break;
    case SoundId::Chime: seconds=0.4f; break;
    case SoundId::Animal: seconds=0.26f; break;
    case SoundId::Click: seconds=0.035f; break;
    default: break;
    }
    const size_t count=static_cast<size_t>(seconds*static_cast<float>(rate));
    std::vector<float> samples(count);
    if (IsInstrument(id)) instrument::Render(id,samples,rate);
    double phase=0,phase2=0;
    for (size_t i=0;i<count;++i) {
        const float t=static_cast<float>(i)/static_cast<float>(rate),p=t/seconds;
        float frequency=440,value=0;
        switch (id) {
        case SoundId::Pop:
            frequency=620-320*p; phase+=twoPi*frequency/rate;
            value=std::sin(static_cast<float>(phase))*std::exp(-p*5.0f); break;
        case SoundId::Bubble:
            frequency=320+620*p*p; phase+=twoPi*frequency/rate;
            value=std::sin(static_cast<float>(phase))*std::exp(-p*3.0f); break;
        case SoundId::Chime:
            phase+=twoPi*880.0/rate; phase2+=twoPi*1320.0/rate;
            value=(std::sin(static_cast<float>(phase))+0.45f*std::sin(static_cast<float>(phase2)))*std::exp(-p*4.0f); break;
        case SoundId::Animal:
            frequency=(p<0.5f?430.0f:520.0f)+std::sin(t*twoPi*7)*12; phase+=twoPi*frequency/rate;
            value=std::sin(static_cast<float>(phase))*(0.6f+0.4f*std::sin(p*3.1415926f)); break;
        case SoundId::Click:
            phase+=twoPi*1500.0/rate;
            value=std::sin(static_cast<float>(phase))*std::exp(-p*6.0f); break;
        default: value=samples[i]; break;   // instrument note rendered above
        }
        const float attack=std::min(1.0f,t/0.005f),release=std::min(1.0f,(seconds-t)/0.012f);
        samples[i]=value*std::max(0.0f,attack)*std::max(0.0f,release);
    }
    float peak=0;
    for (const float s:samples) peak=std::max(peak,std::fabs(s));
    if (peak>0) for (auto& s:samples) s*=synthPeak/peak;
    return samples;
}
inline std::vector<int16_t> ToPcm(const std::vector<float>& samples) {
    std::vector<int16_t> pcm(samples.size());
    for (size_t i=0;i<samples.size();++i)
        pcm[i]=static_cast<int16_t>(std::lround(std::clamp(samples[i],-1.0f,1.0f)*32767.0f));
    return pcm;
}

// Rate limits and mixing bounds. Per-voice gain is a quarter of the volume, so even the
// maximum number of simultaneous voices at full volume sums to synthPeak and never clips.
struct SoundPolicy {
    static constexpr unsigned voiceLimit=4;
    static constexpr size_t queueLimit=8;
    static constexpr std::array<uint64_t,soundCount> minIntervalMs{120,90,250,400,80,
        80,80,80,80, 90,90,90,90, 70,60,60, 70,70,70, 90,90};
    static constexpr float Gain(unsigned volume) noexcept {
        return static_cast<float>(ClampVolume(volume))/static_cast<float>(maxVolume)/static_cast<float>(voiceLimit);
    }
    static constexpr float WorstCasePeak(unsigned volume) noexcept { return synthPeak*Gain(volume)*voiceLimit; }
};

// Backend seam. The real backend is XAudio2; tests use a recording mock.
class Backend {
public:
    virtual ~Backend()=default;
    virtual bool Start(unsigned rate) noexcept=0;
    virtual bool Play(const std::vector<int16_t>& pcm,float gain) noexcept=0;
    virtual unsigned Active() noexcept=0;
    virtual void StopAll() noexcept=0;
    virtual bool Failed() const noexcept=0;
};

// XAudio2 2.9 is part of Windows 10 and later. It is loaded from System32 at first use, so
// KidLock.exe gains no static audio import and no audio thread exists while disabled.
class XAudio2Backend final : public Backend {
    struct Callback final : IXAudio2EngineCallback {
        std::atomic<bool> critical{false};
        void STDMETHODCALLTYPE OnProcessingPassStart() noexcept override {}
        void STDMETHODCALLTYPE OnProcessingPassEnd() noexcept override {}
        void STDMETHODCALLTYPE OnCriticalError(HRESULT) noexcept override { critical.store(true); }
    } callback_;
    HMODULE module_=nullptr;
    IXAudio2* engine_=nullptr;
    IXAudio2MasteringVoice* master_=nullptr;
    std::array<IXAudio2SourceVoice*,SoundPolicy::voiceLimit> voices_{};
    bool failed_=false;
    void Release() noexcept {
        for (auto*& voice:voices_) if (voice) { voice->Stop(); voice->FlushSourceBuffers(); voice->DestroyVoice(); voice=nullptr; }
        if (master_) { master_->DestroyVoice(); master_=nullptr; }
        if (engine_) { engine_->StopEngine(); engine_->UnregisterForCallbacks(&callback_); engine_->Release(); engine_=nullptr; }
        if (module_) { FreeLibrary(module_); module_=nullptr; }
    }
    static bool Idle(IXAudio2SourceVoice* voice) noexcept {
        XAUDIO2_VOICE_STATE state{}; voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
        return state.BuffersQueued==0;
    }
public:
    XAudio2Backend()=default;
    XAudio2Backend(const XAudio2Backend&)=delete;
    XAudio2Backend& operator=(const XAudio2Backend&)=delete;
    ~XAudio2Backend() override { Release(); }
    bool Start(unsigned rate) noexcept override {
        using Create=HRESULT(WINAPI*)(IXAudio2**,UINT32,XAUDIO2_PROCESSOR);
        module_=LoadLibraryExW(L"XAudio2_9.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto create=module_?reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(module_,"XAudio2Create"))):nullptr;
        WAVEFORMATEX format{};
        format.wFormatTag=WAVE_FORMAT_PCM; format.nChannels=1; format.nSamplesPerSec=rate;
        format.wBitsPerSample=16; format.nBlockAlign=2; format.nAvgBytesPerSec=rate*2;
        bool ok=create && SUCCEEDED(create(&engine_,0,XAUDIO2_DEFAULT_PROCESSOR)) &&
            SUCCEEDED(engine_->RegisterForCallbacks(&callback_)) &&
            SUCCEEDED(engine_->CreateMasteringVoice(&master_));
        for (auto*& voice:voices_) ok=ok && SUCCEEDED(engine_->CreateSourceVoice(&voice,&format));
        if (!ok) { failed_=true; Release(); }
        return ok;
    }
    bool Play(const std::vector<int16_t>& pcm,float gain) noexcept override {
        if (failed_ || !engine_ || pcm.empty()) return false;
        for (auto* voice:voices_) if (voice && Idle(voice)) {
            XAUDIO2_BUFFER buffer{};
            buffer.Flags=XAUDIO2_END_OF_STREAM;
            buffer.AudioBytes=static_cast<UINT32>(pcm.size()*sizeof(int16_t));
            buffer.pAudioData=reinterpret_cast<const BYTE*>(pcm.data());
            if (FAILED(voice->SetVolume(gain)) || FAILED(voice->SubmitSourceBuffer(&buffer)) || FAILED(voice->Start())) {
                failed_=true; return false;
            }
            return true;
        }
        return false;
    }
    unsigned Active() noexcept override {
        unsigned n=0; for (auto* voice:voices_) if (voice && !Idle(voice)) ++n; return n;
    }
    void StopAll() noexcept override {
        for (auto* voice:voices_) if (voice) { voice->Stop(); voice->FlushSourceBuffers(); }
    }
    bool Failed() const noexcept override { return failed_ || callback_.critical.load(); }
};

// Statistics for diagnostics. Counts only; never what the child pressed.
struct AudioStats {
    uint64_t played=0,rateLimited=0,dropped=0,cancelled=0;
    bool started=false,initFailed=false,deviceLost=false;
};

// Owned by one thread (the overlay display thread or the preview window thread).
// Requests are rate limited per sound, queued in a fixed queue and played by Pump on
// bounded voices. Cancel clears everything immediately; destruction releases the device.
class AudioEngine final {
public:
    using Factory=std::function<std::unique_ptr<Backend>()>;
private:
    AudioSettings settings_;
    Factory factory_;
    std::unique_ptr<Backend> backend_;
    std::array<std::vector<int16_t>,soundCount> bank_{};
    std::array<SoundId,SoundPolicy::queueLimit> queue_{};
    std::array<uint64_t,soundCount> last_{};
    std::array<bool,soundCount> heard_{};
    size_t count_=0;
    AudioStats stats_;
    bool Ready() {
        if (backend_) return true;
        if (stats_.initFailed || stats_.deviceLost) return false;   // never retried in one session
        backend_=factory_?factory_():nullptr;
        if (!backend_ || !backend_->Start(sampleRate)) { backend_.reset(); stats_.initFailed=true; return false; }
        stats_.started=true;
        return true;
    }
public:
    explicit AudioEngine(AudioSettings settings,Factory factory=[] { return std::make_unique<XAudio2Backend>(); })
        :settings_(settings),factory_(std::move(factory)) { settings_.volume=ClampVolume(settings_.volume); }
    AudioEngine(const AudioEngine&)=delete;
    AudioEngine& operator=(const AudioEngine&)=delete;
    ~AudioEngine() { Cancel(); backend_.reset(); }
    // Returns whether the request was accepted into the queue.
    bool Request(SoundId id,uint64_t nowMs) noexcept {
        const auto index=static_cast<size_t>(id);
        if (!settings_.Audible() || index>=soundCount || stats_.initFailed || stats_.deviceLost) return false;
        if (heard_[index] && nowMs-last_[index]<SoundPolicy::minIntervalMs[index]) { ++stats_.rateLimited; return false; }
        if (count_>=SoundPolicy::queueLimit) { ++stats_.dropped; return false; }
        heard_[index]=true; last_[index]=nowMs;
        queue_[count_++]=id;
        return true;
    }
    // Plays queued sounds on free voices; sounds without a free voice are dropped, never
    // delayed, so the queue cannot build up latency.
    void Pump() {
        if (!count_) return;
        if (!Ready()) { stats_.dropped+=count_; count_=0; return; }
        if (backend_->Failed()) { stats_.deviceLost=true; stats_.dropped+=count_; count_=0; backend_.reset(); return; }
        const float gain=SoundPolicy::Gain(settings_.volume);
        for (size_t i=0;i<count_;++i) {
            const auto index=static_cast<size_t>(queue_[i]);
            if (bank_[index].empty()) bank_[index]=ToPcm(Synthesize(queue_[i]));
            if (backend_->Active()<SoundPolicy::voiceLimit && backend_->Play(bank_[index],gain)) ++stats_.played;
            else ++stats_.dropped;
        }
        count_=0;
        if (backend_->Failed()) { stats_.deviceLost=true; backend_.reset(); }
    }
    void Cancel() noexcept {
        stats_.cancelled+=count_; count_=0;
        if (backend_) backend_->StopAll();
    }
    size_t queued() const noexcept { return count_; }
    bool active() const noexcept { return backend_!=nullptr; }
    const AudioStats& stats() const noexcept { return stats_; }
    const AudioSettings& settings() const noexcept { return settings_; }
    // Applies a Ctrl + Shift + Up / Down change and returns the new settings. Lowering to
    // zero or muting does not cut sounds already playing; they end within 400 ms.
    AudioSettings AdjustVolume(int deltaSteps) noexcept {
        settings_=audio::AdjustVolume(settings_,deltaSteps);
        return settings_;
    }
};

// Recording backend for unattended tests: nothing reaches a device.
class MockBackend final : public Backend {
public:
    struct Log { unsigned starts=0,plays=0,stops=0; float lastGain=0; size_t lastSamples=0; bool failStart=false,failNow=false; unsigned busy=0; };
private:
    std::shared_ptr<Log> log_;
public:
    explicit MockBackend(std::shared_ptr<Log> log):log_(std::move(log)) {}
    bool Start(unsigned) noexcept override { ++log_->starts; return !log_->failStart; }
    bool Play(const std::vector<int16_t>& pcm,float gain) noexcept override {
        ++log_->plays; log_->lastGain=gain; log_->lastSamples=pcm.size(); return true;
    }
    unsigned Active() noexcept override { return log_->busy; }
    void StopAll() noexcept override { ++log_->stops; }
    bool Failed() const noexcept override { return log_->failNow; }
};
}
