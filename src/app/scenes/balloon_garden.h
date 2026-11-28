#pragma once
#include "scene.h"

namespace kidlock {
// Balloon Garden: keys float a new balloon up from the meadow, a click pops the balloon
// under the pointer (a right click lets one go at the pointer), the wheel sends a gentle
// gust of wind that pushes balloons, clouds, grass and flowers sideways and then calms.
// A friendly rabbit breathes, blinks, wiggles its ears and hops when something happens
// near it. Explorer adds heart and star balloons and an optional, unscored "find" glow.
class BalloonGarden final : public Scene {
public:
    enum class Shape : unsigned { Round, Heart, Star };
    struct Balloon {
        float x=0,y=0,radius=28,age=0,speed=28,sway=0,popAge=0,lifetime=16;
        unsigned color=0; Shape shape=Shape::Round; bool active=false,popping=false;
        float Visible() const noexcept {
            const float in=animation::EaseOut(age/0.35f);
            const float out=std::clamp((lifetime-age)/1.2f,0.0f,1.0f);
            return popping?0:in*out;
        }
        float DrawX(double) const noexcept { return x+std::sin(age*0.9f+sway)*radius*0.35f; }
    };
    static constexpr size_t capacity=24;
    static constexpr float popSeconds=0.2f,windSpeed=40.0f;
private:
    std::array<Balloon,capacity> balloons_{};
    Character rabbit_{};
    float clouds_=0;
    int prompt_=-1;                 // balloon index highlighted for Explorer, or -1
    double nextPrompt_=6,promptUntil_=0;
    float Ground() const noexcept { return height_*0.88f; }
    void OnResize(float sx,float sy) noexcept override {
        for (auto& b:balloons_) { b.x*=sx; b.y*=sy; }
    }
    void OnLayout() noexcept override {
        rabbit_.hitWidth=34; rabbit_.hitHeight=48; rabbit_.hitLift=42;
        rabbit_.Place(std::max(width_*0.2f,90*unit_),Ground(),ObjectScale()*0.95f);
    }
    void Pop(Balloon& balloon) noexcept {
        balloon.popping=true; balloon.popAge=0;
        Burst(balloon.DrawX(time_),balloon.y,balloon.color,profile_.burst);
        cues_.Add(SoundId::Pop);
        if (&balloon-balloons_.data()==prompt_) {
            for (unsigned i=0;i<3;++i) Emit(balloon.x+(Random()-0.5f)*30*unit_,balloon.y,2,
                (Random()-0.5f)*20*unit_,-30*unit_,1.1f,6*unit_,ParticleKind::Sparkle);
            cues_.Add(SoundId::Chime); prompt_=-1; nextPrompt_=time_+7;
        }
        if (rabbit_.Distance2(balloon.x,balloon.y)<260*260*unit_*unit_ && rabbit_.Trigger(CharacterAction::Hop))
            cues_.Add(SoundId::Animal);
    }
    Balloon* Under(float x,float y,float tolerance) noexcept {
        Balloon* best=nullptr; float bestDistance=1e30f;
        for (auto& balloon:balloons_) if (balloon.active && !balloon.popping) {
            const float r=balloon.radius*tolerance;
            const float dx=x-balloon.DrawX(time_),dy=(y-balloon.y)*0.85f;
            const float d=dx*dx+dy*dy;
            if (d<=r*r && d<bestDistance) { best=&balloon; bestDistance=d; }
        }
        return best;
    }
    InteractionOutcome OnKey() noexcept override {
        if (!Spawn(width_*(0.12f+Random()*0.76f),Ground()-20*unit_)) return InteractionOutcome::Throttled;
        cues_.Add(SoundId::Chime);
        return InteractionOutcome::Ambient;
    }
    InteractionOutcome OnClick(unsigned button) noexcept override {
        if (button==1) {
            if (rabbit_.Hit(pointerX_,pointerY_,traits_.hitTolerance)) {
                if (rabbit_.Trigger(CharacterAction::Hop)) cues_.Add(SoundId::Animal);
                return InteractionOutcome::Object;
            }
            if (auto* balloon=Under(pointerX_,pointerY_,traits_.hitTolerance)) { Pop(*balloon); return InteractionOutcome::Object; }
            // Younger profiles: a miss still answers gently with the nearest balloon.
            if (traits_.anywhereClicks)
                if (auto* balloon=Under(pointerX_,pointerY_,traits_.hitTolerance*3.0f)) { Pop(*balloon); return InteractionOutcome::Object; }
        }
        cues_.Add(SoundId::Click);
        if (!Spawn(pointerX_,pointerY_)) Burst(pointerX_,pointerY_,4,std::min(2u,profile_.burst));
        return InteractionOutcome::Ambient;
    }
    void OnWheel(int) noexcept override {
        for (unsigned i=0;i<std::min(2u,profile_.burst);++i)
            Emit(pointerX_+(Random()-0.5f)*30*unit_,pointerY_,i%5,breeze_*40*unit_,-10*unit_,1.4f,4*unit_,ParticleKind::Petal);
    }
    void OnUpdate(float dt) noexcept override {
        clouds_+=dt*(5.0f+14.0f*std::fabs(breeze_));
        if (clouds_>100000) clouds_=0;
        for (auto& balloon:balloons_) if (balloon.active) {
            if (balloon.popping) {
                balloon.popAge+=dt; if (balloon.popAge>=popSeconds) balloon.active=false;
                continue;
            }
            balloon.age+=dt; balloon.y-=balloon.speed*dt;
            // Wind drift: larger balloons move a little less; never leaves the screen sideways.
            balloon.x=std::clamp(balloon.x+breeze_*windSpeed*unit_*dt*(30/std::max(20.0f,balloon.radius/ObjectScale())),
                balloon.radius,std::max(balloon.radius,width_-balloon.radius));
            if (balloon.age>=balloon.lifetime || balloon.y< -balloon.radius*3) balloon.active=false;
        }
        rabbit_.Update(dt,pointerX_,pointerY_,Random());
        if (prompt_>=0 && (!balloons_[static_cast<size_t>(prompt_)].active || time_>=promptUntil_)) { prompt_=-1; nextPrompt_=time_+6; }
        if (traits_.findPrompts && prompt_<0 && time_>=nextPrompt_ && BalloonCount()>=2) {
            const size_t start=static_cast<size_t>(Random()*capacity);
            for (size_t i=0;i<capacity;++i) {
                const auto& b=balloons_[(start+i)%capacity];
                if (b.active && !b.popping && b.age>1 && b.lifetime-b.age>5) {
                    prompt_=static_cast<int>((start+i)%capacity); promptUntil_=time_+8; break;
                }
            }
            if (prompt_<0) nextPrompt_=time_+2;
        }
    }
    bool OnBusy() const noexcept override { return BalloonCount()!=0 || rabbit_.Busy(); }
public:
    explicit BalloonGarden(SceneConfig config={}) noexcept:Scene(config,0x7242A19Du) { OnLayout(); }
    SceneId id() const noexcept override { return SceneId::BalloonGarden; }
    bool Spawn(float x,float y) noexcept {
        if (!std::isfinite(x) || !std::isfinite(y) || !SpawnReady() || BalloonCount()>=profile_.maxObjects) return false;
        for (auto& balloon:balloons_) if (!balloon.active) {
            const auto shape=traits_.shapes?static_cast<Shape>(static_cast<unsigned>(Random()*3)%3):Shape::Round;
            // Baby keeps sizes uniform and large; older profiles vary them for visual interest.
            const float radius=!traits_.characterActions?32+Random()*6:26+Random()*16;
            balloon={std::clamp(x,0.0f,width_),std::clamp(y,0.0f,height_),radius*ObjectScale(),0,
                (24+Random()*12)*Speed(),Random()*6.28f,0,16,static_cast<unsigned>(Random()*5)%5,shape,true,false};
            SpawnUsed();
            return true;
        }
        return false;
    }
    void Seed() noexcept override {
        OnLayout();
        const float positions[][2]={{0.36f,0.42f},{0.56f,0.3f},{0.74f,0.48f}};
        unsigned color=0;
        for (const auto& p:positions)
            for (auto& balloon:balloons_) if (!balloon.active) {
                balloon={width_*p[0],height_*p[1],34*ObjectScale(),3,0,static_cast<float>(color),0,16,color,
                    traits_.shapes?static_cast<Shape>(color%3):Shape::Round,true,false};
                ++color; break;
            }
    }
    size_t BalloonCount() const noexcept {
        return static_cast<size_t>(std::count_if(balloons_.begin(),balloons_.end(),
            [](const Balloon& b) { return b.active; }));
    }
    const auto& balloons() const noexcept { return balloons_; }
    const Character& rabbit() const noexcept { return rabbit_; }
    int prompt() const noexcept { return prompt_; }
    float clouds() const noexcept { return clouds_; }
};
}
