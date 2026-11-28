#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "animation.h"
#include "age_profile.h"
#include "interaction.h"
#include "character.h"

namespace kidlock {
// Minimal scene abstraction: pure, deterministic, bounded models in DIP space. Scenes
// receive only semantic interactions, never own timers, never play audio themselves (they
// queue bounded cues) and never influence suppression or recovery. Drawing lives in
// rendering/scene_renderer.h.
enum class SceneId : unsigned { BalloonGarden, AnimalForest, OceanWorld, Count };
enum class Intensity : unsigned { Gentle, Normal, Lively, Count };
constexpr unsigned sceneCount=static_cast<unsigned>(SceneId::Count);

// Centralized intensity presets; Gentle is the default. Intensity controls frequency and
// amount of motion; the age profile (age_profile.h) controls interaction complexity.
struct IntensityProfile {
    float spawnInterval;   // minimum seconds between new objects
    unsigned maxObjects;   // simultaneous primary objects (balloons, flowers, fish)
    float speed;           // motion multiplier
    unsigned burst;        // particles per pop or splash
    float trailInterval;   // seconds between pointer-trail particles
};
constexpr IntensityProfile Profile(Intensity intensity) noexcept {
    switch (intensity) {
    case Intensity::Lively: return {0.15f,24,1.2f,7,0.05f};
    case Intensity::Normal: return {0.25f,16,1.0f,5,0.08f};
    default: return {0.45f,10,0.8f,3,0.14f};
    }
}
struct SceneConfig {
    Intensity intensity=Intensity::Gentle;
    AgeProfile age=AgeProfile::Baby;
    bool prompts=true;     // Explorer "find" highlights; ignored by profiles without them
};
enum class ParticleKind : unsigned { Dot, Sparkle, Petal, Bubble };
struct Particle {
    float x=0,y=0,vx=0,vy=0,age=0,lifetime=0.6f,size=4;
    unsigned color=0; ParticleKind kind=ParticleKind::Dot; bool active=false;
};
// Gentle click feedback: one expanding ring at the virtual pointer.
struct Pulse { float x=0,y=0,age=0; bool active=false; static constexpr float seconds=0.45f; };

class Scene {
public:
    static constexpr size_t particleCapacity=64;
    static constexpr float gustStep=0.35f,breezeSeconds=3.0f,busyBreeze=0.15f;
protected:
    IntensityProfile profile_;
    AgeTraits traits_;
    Intensity intensity_;
    AgeProfile age_;
    std::array<Particle,particleCapacity> particles_{};
    Pulse pulse_{};
    InteractionGate gate_{};
    SoundCues cues_{};
    float width_=960,height_=600,pointerX_=480,pointerY_=300,unit_=1;
    // Wheel-driven breeze (wind, sway or water current) in [-1, 1]. Each wheel step adds a
    // bounded gust; it decays back to calm with a time constant of breezeSeconds.
    float breeze_=0;
    double time_=0,nextSpawn_=0,nextTrail_=0;
    uint32_t random_;
    bool sized_=false;
    float Random() noexcept {
        random_=random_*1664525u+1013904223u;
        return static_cast<float>(random_>>8)/16777216.0f;
    }
    // Interactive objects scale with the smaller screen side and the age profile, never
    // with the aspect ratio, so nothing is stretched on ultrawide or portrait displays.
    float ObjectScale() const noexcept { return unit_*traits_.objectScale; }
    float Speed() const noexcept { return profile_.speed*traits_.speedScale*unit_; }
    bool SpawnReady() const noexcept { return time_+0.000001>=nextSpawn_; }
    void SpawnUsed() noexcept { nextSpawn_=time_+profile_.spawnInterval; }
    void Emit(float x,float y,unsigned color,float vx,float vy,float lifetime,float size,
        ParticleKind kind=ParticleKind::Dot) noexcept {
        for (auto& particle:particles_) if (!particle.active) {
            particle={x,y,vx,vy,0,lifetime,size,color,kind,true}; return;
        }
    }
    void Burst(float x,float y,unsigned color,unsigned count,ParticleKind kind=ParticleKind::Sparkle) noexcept {
        for (unsigned i=0;i<count;++i) {
            const float angle=animation::pi*2*(static_cast<float>(i)+Random()*0.5f)/static_cast<float>(std::max(1u,count));
            const float speed=(26+Random()*18)*Speed();
            Emit(x,y,color,std::cos(angle)*speed,std::sin(angle)*speed-8*unit_,0.7f+Random()*0.2f,
                (3.5f+Random()*2.5f)*unit_,kind);
        }
    }
    static float Distance2(float ax,float ay,float bx,float by) noexcept {
        return (ax-bx)*(ax-bx)+(ay-by)*(ay-by);
    }
    virtual void OnResize(float,float) noexcept {}
    virtual void OnLayout() noexcept {}
    virtual InteractionOutcome OnKey() noexcept { return InteractionOutcome::None; }
    virtual InteractionOutcome OnClick(unsigned) noexcept { return InteractionOutcome::None; }
    virtual void OnWheel(int) noexcept {}
    virtual void OnTrail(float x,float y) noexcept { Emit(x,y,3,0,-4*unit_,0.35f,2.5f*unit_); }
    virtual void OnUpdate(float) noexcept {}
    virtual bool OnBusy() const noexcept { return false; }
public:
    Scene(SceneConfig config,uint32_t seed) noexcept
        :profile_(Profile(config.intensity)),traits_(Traits(config.age)),
         intensity_(config.intensity),age_(config.age),random_(seed) {
        traits_.findPrompts=traits_.findPrompts && config.prompts;
    }
    Scene(const Scene&)=default;
    Scene& operator=(const Scene&)=default;
    virtual ~Scene()=default;
    virtual SceneId id() const noexcept=0;
    // Deterministic still content used by static previews and screenshots.
    virtual void Seed() noexcept {}
    void Resize(float width,float height) noexcept {
        if (!std::isfinite(width) || !std::isfinite(height) || width<1 || height<1) return;
        if (sized_) {
            const float sx=width/width_,sy=height/height_;
            pointerX_*=sx; pointerY_*=sy;
            for (auto& p:particles_) { p.x*=sx; p.y*=sy; }
            pulse_.x*=sx; pulse_.y*=sy;
            OnResize(sx,sy);
        } else { pointerX_=width*0.5f; pointerY_=height*0.5f; sized_=true; }
        width_=width; height_=height;
        unit_=std::clamp(std::min(width_,height_)/600.0f,0.6f,2.2f);
        pointerX_=std::clamp(pointerX_,0.0f,width_); pointerY_=std::clamp(pointerY_,0.0f,height_);
        OnLayout();
    }
    // The single entry point for scene input. Emergency and parent shortcuts never get here.
    InteractionOutcome Interact(const Interaction& input) noexcept {
        switch (input.kind) {
        case InteractionKind::PointerMove: {
            if (!std::isfinite(input.x) || !std::isfinite(input.y)) return InteractionOutcome::None;
            pointerX_=std::clamp(input.relative?pointerX_+input.x:input.x,0.0f,width_);
            pointerY_=std::clamp(input.relative?pointerY_+input.y:input.y,0.0f,height_);
            if (input.delta && time_>=nextTrail_) { OnTrail(pointerX_,pointerY_); nextTrail_=time_+profile_.trailInterval; }
            return InteractionOutcome::None;
        }
        case InteractionKind::KeyPress:
            return gate_.Key(time_)?OnKey():InteractionOutcome::Throttled;
        case InteractionKind::PrimaryClick: case InteractionKind::SecondaryClick: {
            if (!gate_.Click(time_)) return InteractionOutcome::Throttled;
            pulse_={pointerX_,pointerY_,0,true};
            return OnClick(input.kind==InteractionKind::PrimaryClick?1u:2u);
        }
        case InteractionKind::Wheel:
            if (!gate_.Wheel(time_,input.delta)) return InteractionOutcome::Throttled;
            breeze_=std::clamp(breeze_+(input.delta>0?gustStep:-gustStep),-1.0f,1.0f);
            OnWheel(input.delta); return InteractionOutcome::Ambient;
        }
        return InteractionOutcome::None;
    }
    // Convenience wrappers used by previews and tests.
    InteractionOutcome Key(uint32_t vk,bool down,bool repeat) noexcept {
        if (!down || repeat || !OrdinaryKey(vk)) return InteractionOutcome::None;
        return Interact({InteractionKind::KeyPress});
    }
    void Pointer(float x,float y,bool relative=false,bool trail=true) noexcept {
        Interaction input{InteractionKind::PointerMove,x,y,relative,trail?1:0};
        Interact(input);
    }
    InteractionOutcome Click(unsigned button) noexcept {
        if (button!=1 && button!=2) return InteractionOutcome::None;
        return Interact({button==1?InteractionKind::PrimaryClick:InteractionKind::SecondaryClick});
    }
    InteractionOutcome Wheel(int delta) noexcept {
        if (!delta) return InteractionOutcome::None;
        Interaction input{InteractionKind::Wheel}; input.delta=delta;
        return Interact(input);
    }
    // Time-based update. Long gaps are applied in bounded steps and capped, so a stalled
    // frame never makes objects jump; frame rate never changes behaviour.
    void Update(double seconds) noexcept {
        if (!std::isfinite(seconds) || seconds<=0) return;
        double remaining=std::min(seconds,animation::maxCatchUp);
        while (remaining>0) {
            const float dt=static_cast<float>(std::min<double>(remaining,animation::maxStep));
            remaining-=dt;
            time_+=dt;
            for (auto& p:particles_) if (p.active) {
                p.age+=dt; p.x+=p.vx*dt; p.y+=p.vy*dt;
                const float drag=std::max(0.0f,1-dt*1.6f); p.vx*=drag; p.vy*=drag;
                if (p.kind==ParticleKind::Petal) p.vy+=12*unit_*dt;
                if (p.age>=p.lifetime) p.active=false;
            }
            if (pulse_.active) { pulse_.age+=dt; if (pulse_.age>=Pulse::seconds) pulse_.active=false; }
            breeze_-=breeze_*std::min(1.0f,dt/breezeSeconds);
            if (std::fabs(breeze_)<0.02f) breeze_=0;
            OnUpdate(dt);
        }
    }
    size_t ParticleCount() const noexcept {
        return static_cast<size_t>(std::count_if(particles_.begin(),particles_.end(),
            [](const Particle& p) { return p.active; }));
    }
    // Busy: transient motion that deserves the active frame rate (about 30 FPS). Ambient
    // motion (clouds, breathing, seaweed) is drawn at the low ambient rate; Rest is static.
    bool Busy() const noexcept { return ParticleCount()!=0 || pulse_.active || std::fabs(breeze_)>busyBreeze || OnBusy(); }
    SoundCues& cues() noexcept { return cues_; }
    const auto& particles() const noexcept { return particles_; }
    const Pulse& pulse() const noexcept { return pulse_; }
    Intensity intensity() const noexcept { return intensity_; }
    AgeProfile age() const noexcept { return age_; }
    const IntensityProfile& profile() const noexcept { return profile_; }
    const AgeTraits& traits() const noexcept { return traits_; }
    double time() const noexcept { return time_; }
    float width() const noexcept { return width_; }
    float height() const noexcept { return height_; }
    float unit() const noexcept { return unit_; }
    float objectScale() const noexcept { return ObjectScale(); }
    float pointerX() const noexcept { return pointerX_; }
    float pointerY() const noexcept { return pointerY_; }
    float breeze() const noexcept { return breeze_; }
};
}
