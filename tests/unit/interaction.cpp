// P2 interaction tests: semantic input mapping, throttling, easing, hit testing,
// character state machines, age profiles and sound cues. Pure models only: nothing here
// links Direct2D, audio or InputHost, which also shows scenes depend on neither.
#include "../../src/app/scenes/scene_registry.h"
#include "../../src/app/display/input_mapping.h"
#include "../../src/input-host/input/core.h"
#include <iostream>
#include <limits>
using namespace kidlock;
namespace {
int failures=0;
void Check(bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } }
Input Key(uint32_t vk,uint64_t time,bool repeat=false,uint32_t modifiers=0) {
    Input event{}; event.type=InputType::Key; event.message=WM_KEYDOWN; event.vk=vk;
    event.repeat=repeat?1u:0u; event.modifiers=modifiers; event.timeMs=time; return event;
}
void Mapping() {
    const uint64_t now=100000;
    Check(input_mapping::ToInteraction(Key('A',now),now)->kind==InteractionKind::KeyPress,"letter maps to KeyPress");
    Check(!input_mapping::ToInteraction(Key('A',now,true),now),"auto-repeat is ignored");
    for (uint32_t vk:{0x5Bu,0x5Cu,0x5Du,0x7Au,0x7Bu,0x10u,0x11u,0x12u,0x1Bu})
        Check(!input_mapping::ToInteraction(Key(vk,now),now),"system, modifier and emergency keys never reach scenes");
    Check(!input_mapping::ToInteraction(Key('A',now-input_mapping::staleMs-1),now),"stale cosmetic input is dropped");
    Check(input_mapping::ToInteraction(Key('A',now-input_mapping::staleMs),now).has_value(),"fresh input is kept");
    Input up=Key('A',now); up.message=WM_KEYUP;
    Check(!input_mapping::ToInteraction(up,now),"key release is silent");
    Input click{}; click.type=InputType::Button; click.message=WM_LBUTTONDOWN; click.timeMs=now;
    Check(input_mapping::ToInteraction(click,now)->kind==InteractionKind::PrimaryClick,"left button maps to PrimaryClick");
    click.message=WM_RBUTTONDOWN;
    Check(input_mapping::ToInteraction(click,now)->kind==InteractionKind::SecondaryClick,"right button maps to SecondaryClick");
    click.message=WM_LBUTTONUP;
    Check(!input_mapping::ToInteraction(click,now),"button release is silent");
    // Volume keys: Ctrl + Shift + Up / Down, first press only; never a scene interaction.
    Check(input_mapping::VolumeStep(Key(VK_UP,now,false,3))==1,"Ctrl+Shift+Up raises");
    Check(input_mapping::VolumeStep(Key(VK_DOWN,now,false,3))==-1,"Ctrl+Shift+Down lowers");
    Check(input_mapping::VolumeStep(Key(VK_UP,now,false,7))==1,"extra Alt does not block the chord");
    Check(input_mapping::VolumeStep(Key(VK_UP,now,true,3))==0,"auto-repeat does not step");
    Check(input_mapping::VolumeStep(Key(VK_UP,now,false,1))==0 && input_mapping::VolumeStep(Key(VK_UP,now,false,2))==0,
        "both Ctrl and Shift are required");
    Check(input_mapping::VolumeStep(Key(VK_UP,now))==0 && input_mapping::VolumeStep(Key(VK_LEFT,now,false,3))==0 &&
        input_mapping::VolumeStep(Key('A',now,false,3))==0,"other keys are not volume keys");
    {
        auto release=Key(VK_UP,now,false,3); release.message=WM_KEYUP;
        Check(input_mapping::VolumeStep(release)==0,"key release does not step");
        auto sys=Key(VK_DOWN,now,false,3); sys.message=WM_SYSKEYDOWN;
        Check(input_mapping::VolumeStep(sys)==-1,"system key-down also counts");
        Input button{}; button.type=InputType::Button; button.message=WM_LBUTTONDOWN; button.modifiers=3; button.vk=VK_UP;
        Check(input_mapping::VolumeStep(button)==0,"only key events count");
    }
    Check(!input_mapping::ToInteraction(Key(VK_UP,now,false,3),now) && !input_mapping::IsParentChord(Key(VK_UP,now,false,3)),
        "volume keys never reach scenes or the parent menu");
    // Instrument notes follow accepted key presses and clicks; moves, wheel and throttled input are silent.
    Check(PlaysNote(InteractionKind::KeyPress,InteractionOutcome::Ambient) &&
        PlaysNote(InteractionKind::PrimaryClick,InteractionOutcome::Object) &&
        PlaysNote(InteractionKind::SecondaryClick,InteractionOutcome::Ambient),"accepted input plays a note");
    Check(!PlaysNote(InteractionKind::KeyPress,InteractionOutcome::Throttled) &&
        !PlaysNote(InteractionKind::PrimaryClick,InteractionOutcome::None) &&
        !PlaysNote(InteractionKind::Wheel,InteractionOutcome::Ambient) &&
        !PlaysNote(InteractionKind::PointerMove,InteractionOutcome::None),"throttled, wheel and moves are silent");
    Input wheel{}; wheel.type=InputType::Wheel; wheel.wheel=-240; wheel.timeMs=now;
    const auto mapped=input_mapping::ToInteraction(wheel,now);
    Check(mapped && mapped->kind==InteractionKind::Wheel && mapped->delta==-240,"wheel keeps its delta");
    wheel.wheel=0; Check(!input_mapping::ToInteraction(wheel,now),"zero wheel is silent");
    Check(input_mapping::IsParentChord(Key(VK_F11,now,false,3)),"Ctrl+Shift+F11 opens parent controls");
    Check(!input_mapping::IsParentChord(Key(VK_F11,now,false,1)) && !input_mapping::IsParentChord(Key(VK_F11,now,true,3)) &&
        !input_mapping::IsParentChord(Key(VK_F12,now,false,3)),"only the exact parent chord matches");
    // Pointer coalescing sums relative motion and keeps only the latest absolute position.
    Input a{}; a.type=InputType::Move; a.coordinateMode=1; a.x=5; a.y=-2;
    Input b=a; b.x=7; b.y=4;
    Input merged{}; bool pending=false;
    CoalesceMove(merged,pending,a); CoalesceMove(merged,pending,b);
    Check(pending && merged.x==12 && merged.y==2,"relative moves coalesce");
}
void Easing() {
    using namespace animation;
    Check(Clamp01(-1)==0 && Clamp01(2)==1,"clamp");
    Check(EaseIn(5)==1 && EaseOut(-5)==0 && EaseInOut(0.5f)==0.5f,"easing clamps and is symmetric");
    Check(Lerp(10,20,4)==20,"lerp never overshoots");
    Check(std::fabs(Hump(0))<1e-6f && std::fabs(Hump(1))<1e-5f && Hump(0.5f)>0.99f,"hump returns to rest");
    Check(Progress(1e12,0,1)==1 && Progress(0,0,0)==1,"progress is bounded for huge gaps and zero duration");
    bool bounded=true;
    for (double t:{0.0,1.5,1e6,1e12}) bounded=bounded && std::fabs(Oscillate(t,2.0f,3.0f))<=3.0f;
    Check(bounded,"oscillation stays within its amplitude");
}
void Throttle() {
    InteractionGate gate;
    Check(gate.Key(0) && !gate.Key(0.05) && gate.Key(0.2),"key rate limit");
    Check(gate.Click(0) && !gate.Click(0.01) && gate.Click(0.1),"click rate limit");
    for (int i=0;i<100;++i) gate.Wheel(0,120);
    Check(gate.wheelCarry<=1200,"wheel burst carry is bounded");
    SoundCues cues;
    for (int i=0;i<20;++i) cues.Add(SoundId::Pop);
    Check(cues.size()==SoundCues::capacity && cues.dropped()==20-SoundCues::capacity,"sound cues are bounded");
    unsigned drained=0; cues.Drain([&](SoundId) { ++drained; });
    Check(drained==SoundCues::capacity && cues.size()==0,"drain empties the cue list");
    // Scenes throttle rapid presses instead of spawning per event.
    BalloonGarden garden; garden.Resize(800,600);
    Check(garden.Key('A',true,false)!=InteractionOutcome::Throttled,"first key reacts");
    Check(garden.Key('B',true,false)==InteractionOutcome::Throttled,"immediate second key is throttled");
}
void Profiles() {
    const auto baby=Traits(AgeProfile::Baby),toddler=Traits(AgeProfile::Toddler),explorer=Traits(AgeProfile::Explorer);
    Check(SceneConfig{}.age==AgeProfile::Baby && SceneConfig{}.intensity==Intensity::Gentle,"Baby + Gentle is the default");
    Check(baby.hitTolerance>toddler.hitTolerance && toddler.hitTolerance>explorer.hitTolerance,"younger profiles need less precision");
    Check(baby.objectScale>=toddler.objectScale && toddler.objectScale>=explorer.objectScale,"younger profiles get larger objects");
    Check(baby.speedScale<=toddler.speedScale && toddler.speedScale<=explorer.speedScale,"younger profiles move slower");
    Check(!baby.characterActions && toddler.characterActions,"Baby keeps every reaction a simple hop");
    Check(!baby.findPrompts && !toddler.findPrompts && explorer.findPrompts && explorer.shapes,"only Explorer has prompts and shapes");
    Check(ClampAgeProfile(9)==AgeProfile::Baby && ClampAgeProfile(2)==AgeProfile::Explorer,"age clamp");
    // Age profile and intensity are independent choices.
    for (unsigned s=0;s<sceneCount;++s) {
        auto scene=CreateScene(static_cast<SceneId>(s),SceneConfig{Intensity::Lively,AgeProfile::Baby});
        Check(scene->intensity()==Intensity::Lively && scene->age()==AgeProfile::Baby,"profile does not change intensity");
        auto other=CreateScene(static_cast<SceneId>(s),SceneConfig{Intensity::Gentle,AgeProfile::Explorer});
        Check(other->profile().maxObjects==Profile(Intensity::Gentle).maxObjects,"intensity bounds are unaffected by age");
    }
    // Baby forgives a near miss that Explorer does not.
    auto nearMiss=[](AgeProfile age) {
        BalloonGarden garden(SceneConfig{Intensity::Gentle,age});
        garden.Resize(800,600);
        garden.Spawn(400,300);
        const auto& b=garden.balloons()[0];
        garden.Pointer(b.DrawX(garden.time())+70,b.y,false,false);
        garden.Click(1);
        return garden.balloons()[0].popping;
    };
    Check(nearMiss(AgeProfile::Baby),"Baby: near miss still pops");
    Check(!nearMiss(AgeProfile::Explorer),"Explorer: near miss does not pop");
    // Explorer prompts are optional and never appear for other profiles.
    auto prompted=[](AgeProfile age,bool prompts) {
        BalloonGarden garden(SceneConfig{Intensity::Gentle,age,prompts});
        garden.Resize(800,600);
        garden.Update(5.0);
        garden.Spawn(300,560); garden.Update(0.5); garden.Spawn(500,560);
        bool seen=false;
        for (int i=0;i<40;++i) { garden.Update(0.1); seen=seen || garden.prompt()>=0; }
        return seen;
    };
    Check(prompted(AgeProfile::Explorer,true),"Explorer shows an unscored find prompt");
    Check(!prompted(AgeProfile::Explorer,false),"prompts can be turned off");
    Check(!prompted(AgeProfile::Baby,true) && !prompted(AgeProfile::Toddler,true),"no prompts below Explorer");
}
void ClickAt(Scene& scene,const Character& c) {
    scene.Pointer(c.x,c.y-c.hitLift*c.size,false,false);
    scene.Update(0.2);   // clear the click throttle
    scene.Click(1);
}
void Characters() {
    AnimalForest forest(SceneConfig{Intensity::Gentle,AgeProfile::Toddler});
    forest.Resize(960,600);
    const auto& a=forest.animals();
    ClickAt(forest,a[0]); Check(a[0].action==CharacterAction::Hop,"rabbit hops");
    ClickAt(forest,a[2]); Check(a[2].action==CharacterAction::Wave,"bear waves");
    ClickAt(forest,a[1]); Check(a[1].action==CharacterAction::Walk,"duck walks");
    forest.Update(1.0); Check(std::fabs(a[1].x-a[1].homeX)>1,"duck moves away from home");
    ClickAt(forest,a[3]); Check(a[3].action==CharacterAction::Fly,"butterfly flies");
    for (int i=0;i<40;++i) forest.Update(0.1);
    bool settled=true,home=true;
    for (const auto& animal:a) { settled=settled && !animal.Busy(); home=home && animal.x==animal.homeX && animal.y==animal.homeY; }
    Check(settled && home,"every character returns home and idles");
    AnimalForest baby; baby.Resize(960,600);
    ClickAt(baby,baby.animals()[2]); Check(baby.animals()[2].action==CharacterAction::Hop,"Baby bear simply hops");
    // Gaze follows the pointer; blinking happens on its own.
    Character c; c.Place(100,100,1);
    bool blinked=false;
    for (int i=0;i<200;++i) { c.Update(0.05f,300,100-20,0.5f); blinked=blinked || c.Blinking(); }
    Check(c.lookX>0.5f && blinked,"characters look at the pointer and blink");
    Check(!c.Trigger(CharacterAction::None) && c.Trigger(CharacterAction::Hop) && !c.Trigger(CharacterAction::Wave),
        "one action at a time");
    // Ocean: fish notice a nearby pointer and dart when touched; starfish spin; jellyfish floats.
    OceanWorld ocean; ocean.Resize(960,600); ocean.Seed();
    const auto& fish=ocean.fish()[0];
    ocean.Pointer(fish.x,fish.y,false,false); ocean.Update(0.05);
    Check(fish.attentive,"fish notices the pointer");
    ocean.Update(0.2); ocean.Pointer(fish.x,fish.y,false,false); ocean.Click(1);
    Check(fish.dart>0,"touched fish darts");
    ocean.Update(0.2); ClickAt(ocean,ocean.stars()[1]);
    Check(ocean.stars()[1].action==CharacterAction::Spin,"starfish spins");
    ocean.Update(0.2); ClickAt(ocean,ocean.jelly());
    Check(ocean.jelly().action==CharacterAction::Float,"jellyfish floats");
}
// P3 distinctive interactions: wheel breeze, nearest-animal wake-up, butterfly visit,
// fish attraction, bubble ring, balloon size variation, starfish clear of the caption band.
void Distinctive() {
    // The breeze is bounded, set only by the wheel and decays back to calm.
    BalloonGarden garden(SceneConfig{Intensity::Normal,AgeProfile::Toddler}); garden.Resize(960,600);
    Check(garden.breeze()==0,"no breeze at rest");
    for (int i=0;i<20;++i) { garden.Wheel(120); garden.Update(0.2); }
    Check(garden.breeze()>0.5f && garden.breeze()<=1.0f,"wheel builds a bounded breeze");
    garden.Wheel(-120); garden.Update(0.2);
    for (int i=0;i<200;++i) garden.Update(0.1);
    Check(garden.breeze()==0 && !garden.Busy(),"breeze calms down and stops costing frames");
    // Balloons drift with the wind but never leave the screen sideways.
    garden.Pointer(480,300); garden.Update(0.5); garden.Key('A',true,false); garden.Update(0.1);
    float before=-1; for (const auto& b:garden.balloons()) if (b.active) { before=b.x; break; }
    for (int i=0;i<12;++i) { garden.Wheel(120); garden.Update(0.16); }
    float after=-1; for (const auto& b:garden.balloons()) if (b.active) { after=b.x; break; }
    Check(before>=0 && after>before,"balloons follow the wind");
    for (int i=0;i<300;++i) { garden.Wheel(120); garden.Update(0.16); }
    for (const auto& b:garden.balloons()) if (b.active) Check(b.x>=0 && b.x<=garden.width(),"balloons stay on screen in wind");
    // Size variation only above Baby.
    auto spread=[](AgeProfile age) {
        BalloonGarden g(SceneConfig{Intensity::Lively,age}); g.Resize(960,600);
        float lo=1e9f,hi=0;
        for (int i=0;i<40;++i) { g.Key('A',true,false); g.Update(0.2); }
        for (const auto& b:g.balloons()) if (b.active) { lo=std::min(lo,b.radius/g.objectScale()); hi=std::max(hi,b.radius/g.objectScale()); }
        return hi-lo;
    };
    Check(spread(AgeProfile::Baby)<=6.01f && spread(AgeProfile::Explorer)>6.5f,"Baby balloons stay uniform, older profiles vary");
    // A key wakes the animal nearest the pointer.
    AnimalForest forest(SceneConfig{Intensity::Gentle,AgeProfile::Toddler}); forest.Resize(960,600);
    const auto& a=forest.animals();
    forest.Pointer(a[2].x,a[2].y-40,false,false); forest.Update(0.2); forest.Key('A',true,false);
    Check(a[2].action==CharacterAction::Wave,"key wakes the bear when the pointer is near it");
    for (int i=0;i<30;++i) forest.Update(0.1);
    forest.Pointer(a[0].x,a[0].y-40,false,false); forest.Update(0.2); forest.Key('B',true,false);
    Check(a[0].action==CharacterAction::Hop,"key wakes the rabbit when the pointer is near it");
    // A right click calls the butterfly toward the pointer.
    for (int i=0;i<30;++i) forest.Update(0.1);
    forest.Pointer(150,200,false,false); forest.Update(0.2); forest.Click(2);
    Check(a[3].action==CharacterAction::Fly && a[3].moveX==150,"right click calls the butterfly");
    // Fish drift toward the pointer's depth; a right click releases a bounded bubble ring.
    OceanWorld ocean; ocean.Resize(960,600); ocean.Seed();
    const auto& fish=ocean.fish()[0];
    const float target=fish.baseY+60;
    const float start=fish.baseY;
    for (int i=0;i<20;++i) { ocean.Pointer(fish.x+20,target,false,false); ocean.Update(0.1); }
    Check(fish.baseY>start+5 && fish.baseY<=target,"curious fish drift toward the pointer");
    const size_t bubbles=ocean.BubbleCount();
    ocean.Pointer(300,300,false,false); ocean.Update(0.2); ocean.Click(2);
    Check(ocean.BubbleCount()<=bubbles+OceanWorld::ringBubbles && ocean.BubbleCount()>bubbles,"right click makes a bubble ring");
    for (int i=0;i<50;++i) { ocean.Update(0.1); ocean.Click(2); }
    Check(ocean.BubbleCount()<=OceanWorld::bubbleCapacity,"bubble rings stay bounded");
    // Starfish stay clear of the bottom caption band on every aspect ratio.
    for (const auto& size:{std::pair{960.0f,600.0f},std::pair{2560.0f,1080.0f},std::pair{1080.0f,1920.0f},std::pair{1280.0f,720.0f}}) {
        OceanWorld o; o.Resize(size.first,size.second);
        for (const auto& star:o.stars()) Check(star.y+24*star.size<=size.second-50,"starfish above the caption band");
    }
}
void Bounds() {
    for (unsigned s=0;s<sceneCount;++s)
        for (unsigned age=0;age<3;++age) {
            auto scene=CreateScene(static_cast<SceneId>(s),SceneConfig{Intensity::Lively,static_cast<AgeProfile>(age)});
            scene->Resize(2560,1080);   // ultrawide
            for (unsigned i=0;i<800;++i) {
                scene->Key('A'+i%26,true,false);
                scene->Pointer(static_cast<float>((i*97)%2560),static_cast<float>((i*31)%1080));
                scene->Click(1+i%2); scene->Wheel(120);
                scene->Update(0.04);
                scene->cues().Clear();
            }
            Check(scene->ParticleCount()<=Scene::particleCapacity,"particles bounded on ultrawide");
            const double before=scene->time();
            scene->Update(1e9);
            Check(scene->time()-before<=animation::maxCatchUp+1e-6,"huge time jumps are capped");
            scene->Resize(600,1000);    // portrait
            Check(scene->unit()==1.0f,"object scale follows the shorter side, not the aspect ratio");
            scene->Update(std::numeric_limits<double>::quiet_NaN());
            Check(std::isfinite(scene->time()),"NaN time is ignored");
        }
}
}
int main() {
    Mapping(); Easing(); Throttle(); Profiles(); Characters(); Distinctive(); Bounds();
    if (failures) std::cerr<<failures<<" interaction checks failed\n";
    return failures?1:0;
}
