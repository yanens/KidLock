#pragma once
#include <algorithm>
#include <cmath>

namespace kidlock::animation {
// Small time-based animation helpers. Every function is pure and bounded; inputs outside
// [0, 1] are clamped so a large elapsed-time jump can never overshoot.
constexpr float pi=3.14159265f;
constexpr float Clamp01(float t) noexcept { return t<0?0:(t>1?1:t); }
constexpr float Lerp(float a,float b,float t) noexcept { return a+(b-a)*Clamp01(t); }
constexpr float EaseIn(float t) noexcept { t=Clamp01(t); return t*t; }
constexpr float EaseOut(float t) noexcept { t=Clamp01(t); return 1-(1-t)*(1-t); }
constexpr float EaseInOut(float t) noexcept {
    t=Clamp01(t); return t<0.5f?2*t*t:1-2*(1-t)*(1-t);
}
// Smooth hump 0 -> 1 -> 0 over the progress range, used for hops and pulses.
inline float Hump(float t) noexcept { return std::sin(pi*Clamp01(t)); }
// Bounded oscillation with a fixed amplitude. Phase keeps several objects out of step.
inline float Oscillate(double time,float period,float amplitude,float phase=0) noexcept {
    if (!(period>0)) return 0;
    const double cycles=time/static_cast<double>(period);
    const float fraction=static_cast<float>(cycles-std::floor(cycles));
    return std::sin(2*pi*fraction+phase)*amplitude;
}
// Progress of a short transition that started at `start` and lasts `duration` seconds.
inline float Progress(double now,double start,float duration) noexcept {
    if (!(duration>0)) return 1;
    return Clamp01(static_cast<float>((now-start)/duration));
}
// Largest simulation step. Longer gaps (a stalled frame, a resumed preview) are applied in
// bounded steps by Scene::Update, so motion never jumps through objects or the screen.
constexpr float maxStep=0.1f;
constexpr double maxCatchUp=2.0;
}
