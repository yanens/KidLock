#pragma once
#include "scene.h"

namespace kidlock {
// Ocean World: fish glide along gentle wave paths, slow down, look at and drift toward the
// virtual pointer when it comes close, and dart ahead when clicked. Keys release bubbles and
// a new fish, a right click releases a small ring of bubbles, starfish spin when clicked and
// a jellyfish floats up when touched. The wheel stirs a gentle current that bends seaweed
// and carries bubbles and fish sideways. No fluid simulation: every path is a bounded
// closed form.
class OceanWorld final : public Scene {
public:
    struct Fish {
        float x=0,y=0,baseY=0,vx=0,size=1,age=0,phase=0,dart=0,lookX=0,lookY=0;
        unsigned color=0; bool active=false,attentive=false;
        float Fade(float width) const noexcept {
            const float in=animation::EaseOut(age/0.6f);
            const float edge=std::min(x+120,width+120-x);
            return in*std::clamp(edge/80.0f,0.0f,1.0f);
        }
    };
    struct Bubble { float x=0,y=0,radius=5,speed=30,age=0,wobble=0; bool active=false; };
    static constexpr size_t fishCapacity=24,bubbleCapacity=32,starCount=4;
    static constexpr float dartSeconds=1.2f,attraction=0.5f,currentSpeed=30.0f;
    static constexpr unsigned ringBubbles=6;
    static constexpr float captionBand=52.0f; // bottom session hint band in DIPs
private:
    std::array<Fish,fishCapacity> fish_{};
    std::array<Bubble,bubbleCapacity> bubbles_{};
    std::array<Character,starCount> stars_{};
    Character jelly_{};
    float sway_=0;
    int prompt_=-1;
    double nextPrompt_=6,promptUntil_=0;
    void OnResize(float sx,float sy) noexcept override {
        for (auto& f:fish_) { f.x*=sx; f.y*=sy; f.baseY*=sy; f.vx*=sx; }
        for (auto& b:bubbles_) { b.x*=sx; b.y*=sy; }
    }
    void OnLayout() noexcept override {
        // Starfish rest on the sand but stay above the bottom caption band.
        // The lowest point of a star (24 DIPs at size 1) never enters the caption band.
        const float size=ObjectScale()*0.95f;
        const float sand=std::min(height_*0.93f,height_-captionBand-26*size);
        const float spots[starCount]={0.16f,0.41f,0.63f,0.86f};
        for (size_t i=0;i<starCount;++i) {
            stars_[i].hitWidth=24; stars_[i].hitHeight=24; stars_[i].hitLift=0;
            stars_[i].Place(width_*spots[i],sand-(i%2?0.0f:10.0f)*unit_,size);
        }
        jelly_.hitWidth=30; jelly_.hitHeight=40; jelly_.hitLift=0;
        jelly_.Place(width_*0.8f,height_*0.3f,ObjectScale()*0.9f);
    }
    Fish* FishAt(float x,float y,float tolerance) noexcept {
        Fish* best=nullptr; float bestDistance=1e30f;
        for (auto& fish:fish_) if (fish.active) {
            const float rx=34*fish.size*tolerance,ry=22*fish.size*tolerance;
            const float dx=(x-fish.x)/rx,dy=(y-fish.y)/ry,d=dx*dx+dy*dy;
            if (d<=1 && d<bestDistance) { best=&fish; bestDistance=d; }
        }
        return best;
    }
    void Touch(Fish& fish) noexcept {
        fish.dart=dartSeconds;
        Bubbles(fish.x-(fish.vx>0?1.0f:-1.0f)*30*fish.size,fish.y,2);
        cues_.Add(SoundId::Bubble);
        if (&fish-fish_.data()==prompt_) {
            Burst(fish.x,fish.y,2,4,ParticleKind::Sparkle);
            cues_.Add(SoundId::Chime); prompt_=-1; nextPrompt_=time_+7;
        }
    }
    InteractionOutcome OnKey() noexcept override {
        const bool left=Random()<0.5f;
        Bubbles(width_*(0.1f+Random()*0.8f),height_*0.9f,std::min(3u,profile_.burst));
        const bool swam=Swim(left?-40.0f:width_+40.0f,height_*(0.2f+Random()*0.5f),left);
        cues_.Add(SoundId::Bubble);
        return swam?InteractionOutcome::Ambient:InteractionOutcome::Ambient;
    }
    InteractionOutcome OnClick(unsigned button) noexcept override {
        if (button==1) {
            if (auto* fish=FishAt(pointerX_,pointerY_,traits_.hitTolerance)) { Touch(*fish); return InteractionOutcome::Object; }
            for (auto& star:stars_)
                if (star.Hit(pointerX_,pointerY_,traits_.hitTolerance)) {
                    if (star.Trigger(CharacterAction::Spin)) cues_.Add(SoundId::Chime);
                    return InteractionOutcome::Object;
                }
            if (jelly_.Hit(pointerX_,pointerY_,traits_.hitTolerance)) {
                if (jelly_.Trigger(CharacterAction::Float,jelly_.homeX,jelly_.homeY-60*unit_)) cues_.Add(SoundId::Bubble);
                return InteractionOutcome::Object;
            }
            if (traits_.anywhereClicks)
                if (auto* fish=FishAt(pointerX_,pointerY_,traits_.hitTolerance*2.5f)) { Touch(*fish); return InteractionOutcome::Object; }
            Bubbles(pointerX_,pointerY_,profile_.burst);
            cues_.Add(SoundId::Bubble);
            return InteractionOutcome::Ambient;
        }
        BubbleRing(pointerX_,pointerY_);
        cues_.Add(SoundId::Bubble);
        return InteractionOutcome::Ambient;
    }
    void OnWheel(int) noexcept override { Bubbles(pointerX_,pointerY_,std::min(3u,profile_.burst)); }
    void OnTrail(float x,float y) noexcept override { Bubbles(x,y,1,2.5f*unit_); }
    void OnUpdate(float dt) noexcept override {
        sway_+=dt; if (sway_>100000) sway_=0;
        const float attention=150*unit_;
        for (auto& fish:fish_) if (fish.active) {
            fish.age+=dt;
            const float dx=pointerX_-fish.x,dy=pointerY_-fish.y;
            fish.attentive=dx*dx+dy*dy<attention*attention;
            const float follow=std::min(1.0f,dt*5);
            fish.lookX+=((fish.attentive?std::clamp(dx/attention,-1.0f,1.0f):0.0f)-fish.lookX)*follow;
            fish.lookY+=((fish.attentive?std::clamp(dy/attention,-1.0f,1.0f):0.0f)-fish.lookY)*follow;
            const float boost=1+1.6f*animation::EaseOut(fish.dart/dartSeconds);
            fish.dart=std::max(0.0f,fish.dart-dt);
            fish.x+=fish.vx*dt*boost*(fish.attentive && fish.dart<=0?0.4f:1.0f)+breeze_*currentSpeed*unit_*dt;
            // Curious fish drift gently toward the pointer's depth, within the swimming band.
            if (fish.attentive && fish.dart<=0)
                fish.baseY+=(std::clamp(pointerY_,height_*0.12f,height_*0.78f)-fish.baseY)*std::min(1.0f,dt*attraction);
            fish.y=fish.baseY+std::sin(fish.age*0.8f+fish.phase)*12*unit_;
            if (fish.age>=24 || fish.x<-140*unit_ || fish.x>width_+140*unit_) fish.active=false;
        }
        for (auto& bubble:bubbles_) if (bubble.active) {
            bubble.age+=dt; bubble.y-=bubble.speed*dt;
            bubble.x+=std::sin(bubble.age*3+bubble.wobble)*6*unit_*dt+breeze_*currentSpeed*0.8f*unit_*dt;
            if (bubble.age>=8 || bubble.y<-bubble.radius*2) bubble.active=false;
        }
        for (auto& star:stars_) star.Update(dt,pointerX_,pointerY_,Random());
        jelly_.Update(dt,pointerX_,pointerY_,Random());
        if (prompt_>=0 && (!fish_[static_cast<size_t>(prompt_)].active || time_>=promptUntil_)) { prompt_=-1; nextPrompt_=time_+6; }
        if (traits_.findPrompts && prompt_<0 && time_>=nextPrompt_ && FishCount()>=1) {
            for (size_t i=0;i<fishCapacity;++i)
                if (fish_[i].active && fish_[i].age>1 && fish_[i].x>width_*0.15f && fish_[i].x<width_*0.85f) {
                    prompt_=static_cast<int>(i); promptUntil_=time_+7; break;
                }
            if (prompt_<0) nextPrompt_=time_+2;
        }
    }
    bool OnBusy() const noexcept override {
        return FishCount()!=0 || BubbleCount()!=0 || jelly_.Busy() ||
            std::any_of(stars_.begin(),stars_.end(),[](const Character& s) { return s.Busy(); });
    }
public:
    explicit OceanWorld(SceneConfig config={}) noexcept:Scene(config,0x0CEA4B17u) { OnLayout(); }
    SceneId id() const noexcept override { return SceneId::OceanWorld; }
    bool Swim(float x,float y,bool towardRight) noexcept {
        if (!std::isfinite(x) || !std::isfinite(y) || !SpawnReady() || FishCount()>=profile_.maxObjects) return false;
        for (auto& fish:fish_) if (!fish.active) {
            const float speed=(40+Random()*30)*Speed();
            const float base=std::clamp(y,height_*0.12f,height_*0.78f);
            fish={x,base,base,towardRight?speed:-speed,(0.85f+Random()*0.35f)*ObjectScale(),0,Random()*6.28f,0,0,0,
                static_cast<unsigned>(Random()*5)%5,true,false};
            SpawnUsed(); return true;
        }
        return false;
    }
    void Bubbles(float x,float y,unsigned count,float radius=0) noexcept {
        if (!std::isfinite(x) || !std::isfinite(y)) return;
        for (unsigned i=0;i<count;++i)
            for (auto& bubble:bubbles_) if (!bubble.active) {
                bubble={x+(Random()-0.5f)*24*unit_,y,radius>0?radius:(4+Random()*7)*unit_,(26+Random()*22)*Speed(),0,
                    Random()*6.28f,true};
                break;
            }
    }
    // A bounded ring of bubbles around a point (secondary click).
    void BubbleRing(float x,float y) noexcept {
        if (!std::isfinite(x) || !std::isfinite(y)) return;
        const float radius=22*ObjectScale();
        for (unsigned i=0;i<ringBubbles;++i) {
            const float angle=animation::pi*2*static_cast<float>(i)/static_cast<float>(ringBubbles);
            for (auto& bubble:bubbles_) if (!bubble.active) {
                bubble={x+std::cos(angle)*radius,y+std::sin(angle)*radius,(5+Random()*3)*unit_,(30+Random()*10)*Speed(),0,
                    Random()*6.28f,true};
                break;
            }
        }
    }
    void Seed() noexcept override {
        OnLayout();
        const float spots[][3]={{0.3f,0.36f,1},{0.62f,0.52f,-1},{0.44f,0.68f,1}};
        unsigned color=0;
        for (const auto& s:spots)
            for (auto& fish:fish_) if (!fish.active) {
                fish={width_*s[0],height_*s[1],height_*s[1],s[2]*40*unit_,ObjectScale(),2,static_cast<float>(color),0,0,0,color,true,false};
                ++color; break;
            }
        for (int i=0;i<6;++i) Bubbles(width_*(0.2f+0.12f*static_cast<float>(i)),height_*(0.3f+0.07f*static_cast<float>(i%3)),1);
    }
    size_t FishCount() const noexcept {
        return static_cast<size_t>(std::count_if(fish_.begin(),fish_.end(),[](const Fish& f) { return f.active; }));
    }
    size_t BubbleCount() const noexcept {
        return static_cast<size_t>(std::count_if(bubbles_.begin(),bubbles_.end(),[](const Bubble& b) { return b.active; }));
    }
    const auto& fish() const noexcept { return fish_; }
    const auto& bubbles() const noexcept { return bubbles_; }
    const auto& stars() const noexcept { return stars_; }
    const Character& jelly() const noexcept { return jelly_; }
    int prompt() const noexcept { return prompt_; }
    float sway() const noexcept { return sway_; }
};
}
