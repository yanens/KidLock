#pragma once
#include <array>
#include <cstdint>

namespace kidlock {
// Scene-facing semantic interactions. Scenes never see hook records, scan codes, typed
// text or native messages; the display layer (display/input_mapping.h) converts bounded
// InputHost events into these after emergency and parent shortcuts were handled.
enum class InteractionKind : unsigned { KeyPress, PointerMove, PrimaryClick, SecondaryClick, Wheel };
struct Interaction {
    InteractionKind kind=InteractionKind::KeyPress;
    float x=0,y=0;          // PointerMove: absolute scene DIPs, or a relative delta
    bool relative=false;
    int delta=0;            // Wheel: signed notches * 120
};
// What an interaction did. ObjectInteraction and AmbientInteraction are the two results
// of a click or key; Throttled means the rate limiter absorbed it.
enum class InteractionOutcome : unsigned { None, Object, Ambient, Throttled };

// Letters, digits, numpad, punctuation, space, backspace, enter and tab. Modifiers,
// Windows logo keys, Menu, function, media, browser and emergency keys stay silent.
constexpr bool OrdinaryKey(uint32_t vk) noexcept {
    return (vk>=0x30 && vk<=0x5A) || (vk>=0x60 && vk<=0x6F) || (vk>=0xBA && vk<=0xE2) ||
        vk==0x20 || vk==0x08 || vk==0x0D || vk==0x09;
}

// Cosmetic rate limiting, in scene seconds. It only shapes animation: suppression and
// emergency handling happen in InputHost before any event reaches a scene.
struct InteractionGate {
    static constexpr float keyInterval=0.12f,clickInterval=0.08f,wheelInterval=0.15f;
    double nextKey=0,nextClick=0,nextWheel=0;
    int wheelCarry=0;
    bool Key(double now) noexcept { if (now<nextKey) return false; nextKey=now+keyInterval; return true; }
    bool Click(double now) noexcept { if (now<nextClick) return false; nextClick=now+clickInterval; return true; }
    // Wheel bursts accumulate and release at most one step per interval.
    bool Wheel(double now,int delta) noexcept {
        wheelCarry+=delta;
        if (wheelCarry>1200) wheelCarry=1200;
        if (wheelCarry<-1200) wheelCarry=-1200;
        if (now<nextWheel || wheelCarry==0) return false;
        nextWheel=now+wheelInterval; wheelCarry=0; return true;
    }
};

// Short sound cues requested by scenes; audio/audio.h decides whether anything plays.
// The first five are the legacy scene cues; the instrument notes follow in one contiguous
// range. Every sound is synthesized at run time; there are no audio asset files.
enum class SoundId : unsigned {
    Pop, Bubble, Chime, Animal, Click,
    PianoC5, PianoD5, PianoE5, PianoG5,
    GuitarG4, GuitarA4, GuitarC5, GuitarD5,
    DrumKick, DrumBongo, DrumWoodblock,
    XylophoneC5, XylophoneE5, XylophoneA5,
    MusicBoxG5, MusicBoxC6,
    Count
};
constexpr unsigned soundCount=static_cast<unsigned>(SoundId::Count);
constexpr unsigned firstInstrumentSound=static_cast<unsigned>(SoundId::PianoC5);
constexpr unsigned instrumentSoundCount=soundCount-firstInstrumentSound;
constexpr bool IsInstrument(SoundId id) noexcept {
    return static_cast<unsigned>(id)>=firstInstrumentSound && static_cast<unsigned>(id)<soundCount;
}
// Picks one instrument note per accepted key press or click. A deterministic linear
// congruential generator, so tests are reproducible; the same note never plays twice in
// a row so repeated presses always sound different.
class RandomInstrument {
    uint32_t state_;
    unsigned last_=soundCount;
public:
    explicit constexpr RandomInstrument(uint32_t seed=0x2545F491u) noexcept:state_(seed) {}
    constexpr SoundId Next() noexcept {
        state_=state_*1664525u+1013904223u;
        const unsigned pick=(state_>>16)%instrumentSoundCount;
        unsigned index=firstInstrumentSound+pick;
        if (index==last_) index=firstInstrumentSound+(pick+1)%instrumentSoundCount;
        last_=index;
        return static_cast<SoundId>(index);
    }
};
// Interactions that may play an instrument note: accepted key presses and clicks only.
// Pointer moves and the wheel stay silent.
constexpr bool PlaysNote(InteractionKind kind,InteractionOutcome outcome) noexcept {
    return (outcome==InteractionOutcome::Object || outcome==InteractionOutcome::Ambient) &&
        (kind==InteractionKind::KeyPress || kind==InteractionKind::PrimaryClick ||
         kind==InteractionKind::SecondaryClick);
}
// Bounded cue list owned by a scene and drained by its owner after each input frame.
class SoundCues {
public:
    static constexpr size_t capacity=8;
private:
    std::array<SoundId,capacity> cues_{};
    size_t count_=0;
    unsigned dropped_=0;
public:
    void Add(SoundId id) noexcept { if (count_<capacity) cues_[count_++]=id; else ++dropped_; }
    template<class F> void Drain(F&& sink) {
        for (size_t i=0;i<count_;++i) sink(cues_[i]);
        count_=0;
    }
    void Clear() noexcept { count_=0; }
    size_t size() const noexcept { return count_; }
    unsigned dropped() const noexcept { return dropped_; }
};
}
