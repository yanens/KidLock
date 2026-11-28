#pragma once
#include "scene.h"

namespace kidlock {
// Animal Forest: a rabbit, a duck and a bear sit in a sunny clearing and a butterfly
// hovers above. Each is a small bounded state machine (idle, blink, look, react, move).
// Clicking an animal makes it react (rabbit hops, bear waves, duck takes a short walk,
// butterfly flies a loop); keys make a flower bloom and wake the animal nearest the
// pointer; a right click blooms a flower and calls the butterfly over; the wheel sends a
// breeze through trees and flowers with drifting petals. Baby keeps reactions simple.
class AnimalForest final : public Scene {
public:
    enum class Animal : unsigned { Rabbit, Duck, Bear, Butterfly };
    struct Flower { float x=0,y=0,age=0,lifetime=12,scale=1; unsigned color=0; bool active=false; };
    static constexpr size_t capacity=24;
    static constexpr size_t animalCount=4;
private:
    std::array<Character,animalCount> animals_{};
    std::array<Flower,capacity> flowers_{};
    float flutter_=0;
    float Ground() const noexcept { return height_*0.86f; }
    void OnResize(float sx,float sy) noexcept override {
        for (auto& f:flowers_) { f.x*=sx; f.y*=sy; }
    }
    void OnLayout() noexcept override {
        const float s=ObjectScale(),ground=Ground();
        auto& rabbit=animals_[0]; rabbit.hitWidth=32; rabbit.hitHeight=46; rabbit.hitLift=42;
        auto& duck=animals_[1]; duck.hitWidth=40; duck.hitHeight=30; duck.hitLift=28;
        auto& bear=animals_[2]; bear.hitWidth=42; bear.hitHeight=58; bear.hitLift=56;
        auto& fly=animals_[3]; fly.hitWidth=30; fly.hitHeight=26; fly.hitLift=0;
        rabbit.Place(width_*0.22f,ground,0.9f*s);
        duck.Place(width_*0.5f,ground+10*unit_,0.85f*s);
        bear.Place(width_*0.78f,ground,1.05f*s);
        fly.Place(width_*0.5f,height_*0.34f,0.85f*s);
    }
    CharacterAction ActionFor(size_t index) noexcept {
        if (!traits_.characterActions) return index==3?CharacterAction::Fly:CharacterAction::Hop;
        switch (static_cast<Animal>(index)) {
        case Animal::Bear: return CharacterAction::Wave;
        case Animal::Duck: return CharacterAction::Walk;
        case Animal::Butterfly: return CharacterAction::Fly;
        default: return CharacterAction::Hop;
        }
    }
    bool React(size_t index) noexcept {
        auto& animal=animals_[index];
        const auto action=ActionFor(index);
        float tx=animal.homeX,ty=animal.homeY;
        if (action==CharacterAction::Walk) tx=std::clamp(animal.homeX+(Random()<0.5f?-1.0f:1.0f)*90*unit_,40*unit_,width_-40*unit_);
        if (action==CharacterAction::Fly) {
            tx=std::clamp(animal.homeX+(Random()-0.5f)*width_*0.5f,60*unit_,width_-60*unit_);
            ty=std::clamp(animal.homeY+(Random()-0.6f)*height_*0.25f,height_*0.12f,height_*0.55f);
        }
        if (!animal.Trigger(action,tx,ty)) return false;
        cues_.Add(SoundId::Animal);
        return true;
    }
    size_t Nearest() const noexcept {
        size_t best=0; float bestDistance=1e30f;
        for (size_t i=0;i<animalCount;++i) {
            const float d=animals_[i].Distance2(pointerX_,pointerY_);
            if (d<bestDistance) { best=i; bestDistance=d; }
        }
        return best;
    }
    InteractionOutcome OnKey() noexcept override {
        const bool bloomed=Bloom(width_*(0.08f+Random()*0.84f),Ground()+(Random()-0.3f)*height_*0.08f);
        const bool reacted=React(Nearest());
        if (bloomed) cues_.Add(SoundId::Chime);
        return bloomed||reacted?InteractionOutcome::Ambient:InteractionOutcome::Throttled;
    }
    InteractionOutcome OnClick(unsigned button) noexcept override {
        if (button==1) {
            // Foreground priority: the butterfly first, then the closest hit animal.
            if (animals_[3].Hit(pointerX_,pointerY_,traits_.hitTolerance)) { React(3); return InteractionOutcome::Object; }
            size_t best=animalCount; float bestDistance=1e30f;
            for (size_t i=0;i<3;++i)
                if (animals_[i].Hit(pointerX_,pointerY_,traits_.hitTolerance)) {
                    const float d=animals_[i].Distance2(pointerX_,pointerY_);
                    if (d<bestDistance) { best=i; bestDistance=d; }
                }
            if (best<animalCount) { React(best); return InteractionOutcome::Object; }
            if (animals_[3].Distance2(pointerX_,pointerY_)<160*160*unit_*unit_) { React(3); return InteractionOutcome::Object; }
            if (traits_.anywhereClicks)
                for (size_t i=0;i<3;++i)
                    if (animals_[i].Hit(pointerX_,pointerY_,traits_.hitTolerance*2.2f)) { React(i); return InteractionOutcome::Object; }
        }
        if (button==2) {
            // The butterfly visits the pointer (out and back), bounded to the upper meadow.
            auto& fly=animals_[3];
            if (fly.Trigger(CharacterAction::Fly,std::clamp(pointerX_,60*unit_,width_-60*unit_),
                    std::clamp(pointerY_,height_*0.12f,height_*0.7f))) cues_.Add(SoundId::Animal);
        }
        const float y=std::max(pointerY_,height_*0.72f);
        if (Bloom(pointerX_,y)) cues_.Add(SoundId::Chime); else cues_.Add(SoundId::Click);
        Burst(pointerX_,y,2,std::min(3u,profile_.burst),ParticleKind::Petal);
        return InteractionOutcome::Ambient;
    }
    void OnWheel(int) noexcept override {
        for (unsigned i=0;i<std::min(4u,profile_.burst);++i)
            Emit(width_*Random(),-10*unit_,i%5,(Random()-0.5f)*16*unit_+breeze_*50*unit_,26*Speed(),3.5f,5*unit_,ParticleKind::Petal);
    }
    void OnTrail(float x,float y) noexcept override { Emit(x,y,0,0,-6*unit_,0.5f,2.5f*unit_,ParticleKind::Sparkle); }
    void OnUpdate(float dt) noexcept override {
        flutter_+=dt; if (flutter_>100000) flutter_=0;
        for (auto& animal:animals_) animal.Update(dt,pointerX_,pointerY_,Random());
        for (auto& flower:flowers_) if (flower.active) {
            flower.age+=dt; if (flower.age>=flower.lifetime) flower.active=false;
        }
    }
    bool OnBusy() const noexcept override {
        for (const auto& animal:animals_) if (animal.Busy()) return true;
        return std::any_of(flowers_.begin(),flowers_.end(),[](const Flower& f) {
            return f.active && (f.age<1.2f || f.age>f.lifetime-1.5f); });
    }
public:
    explicit AnimalForest(SceneConfig config={}) noexcept:Scene(config,0x51F15EEDu) { OnLayout(); }
    SceneId id() const noexcept override { return SceneId::AnimalForest; }
    bool Bloom(float x,float y) noexcept {
        if (!std::isfinite(x) || !std::isfinite(y) || !SpawnReady() || FlowerCount()>=profile_.maxObjects) return false;
        for (auto& flower:flowers_) if (!flower.active) {
            flower={std::clamp(x,0.0f,width_),std::clamp(y,height_*0.7f,height_),0,12,ObjectScale(),
                static_cast<unsigned>(Random()*5)%5,true};
            SpawnUsed(); return true;
        }
        return false;
    }
    void Seed() noexcept override {
        OnLayout();
        const float spots[][2]={{0.1f,0.9f},{0.36f,0.93f},{0.64f,0.9f},{0.92f,0.92f}};
        unsigned color=0;
        for (const auto& s:spots)
            for (auto& flower:flowers_) if (!flower.active) {
                flower={width_*s[0],height_*s[1],3,12,ObjectScale(),color++,true}; break;
            }
    }
    size_t FlowerCount() const noexcept {
        return static_cast<size_t>(std::count_if(flowers_.begin(),flowers_.end(),
            [](const Flower& f) { return f.active; }));
    }
    const auto& animals() const noexcept { return animals_; }
    const auto& flowers() const noexcept { return flowers_; }
    float flutter() const noexcept { return flutter_; }
};
}
