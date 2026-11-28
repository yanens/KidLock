#pragma once

namespace kidlock {
// Age Profiles are optional interaction presets chosen by the parent. They are not a
// developmental or medical assessment, never change by themselves and never depend on
// usage. Intensity (scene.h) controls how often and how much happens; the age profile
// controls how complex and how precise interaction is. The two are independent.
enum class AgeProfile : unsigned { Baby, Toddler, Explorer, Count };
struct AgeTraits {
    float hitTolerance;    // multiplier on object hit radii (larger = less precision needed)
    float objectScale;     // size multiplier for interactive objects
    float speedScale;      // motion multiplier applied on top of the intensity speed
    bool anywhereClicks;   // a click that misses still produces a gentle response nearby
    bool characterActions; // characters perform distinct actions (wave, walk, fly)
    bool shapes;           // varied, recognizable object shapes (hearts, stars)
    bool findPrompts;      // optional, unscored "find the ..." highlight
};
constexpr AgeTraits Traits(AgeProfile profile) noexcept {
    switch (profile) {
    case AgeProfile::Explorer: return {1.0f,1.0f,1.0f,false,true,true,true};
    case AgeProfile::Toddler: return {1.3f,1.15f,0.9f,true,true,false,false};
    default: return {1.8f,1.35f,0.75f,true,false,false,false};
    }
}
constexpr AgeProfile ClampAgeProfile(unsigned value) noexcept {
    return value<static_cast<unsigned>(AgeProfile::Count)?static_cast<AgeProfile>(value):AgeProfile::Baby;
}
}
