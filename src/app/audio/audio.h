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
constexpr unsigned sampleRate=22050;
constexpr float synthPeak=0.5f;            // every synthesized buffer peaks at or below this

// Deterministic synthesis of the five effects. Each has a soft attack and release so no
// buffer starts or ends with a click, and is normalized to synthPeak.
inline std::vector<float> Synthesize(SoundId id,unsigned rate=sampleRate) {
    constexpr float twoPi=6.2831853f;
    float seconds=0.1f;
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
        default: break;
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
    static constexpr std::array<uint64_t,soundCount> minIntervalMs{120,90,250,400,80};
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
