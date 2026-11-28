#include "../../src/app/scenes/scene_registry.h"
#include <iostream>
#include <limits>
using namespace kidlock;
namespace {
int failures=0;
void Check(bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } }
size_t Objects(const Scene& scene) {
    switch (scene.id()) {
    case SceneId::AnimalForest: return static_cast<const AnimalForest&>(scene).FlowerCount();
    case SceneId::OceanWorld: return static_cast<const OceanWorld&>(scene).FishCount();
    default: return static_cast<const BalloonGarden&>(scene).BalloonCount();
    }
}
void Drive(Scene& scene,unsigned steps) {
    for (unsigned i=0;i<steps;++i) {
        scene.Key('A'+i%26,true,false);
        scene.Pointer(static_cast<float>((i*37)%900),static_cast<float>((i*53)%560));
        if (i%3==0) scene.Click(1+i%2);
        if (i%5==0) scene.Wheel(i%2?120:-120);
        scene.Update(0.05);
    }
}
void Generic(SceneId id) {
    for (unsigned level=0;level<static_cast<unsigned>(Intensity::Count);++level) {
        const auto intensity=static_cast<Intensity>(level);
        auto scene=CreateScene(id,intensity);
        Check(scene->id()==id,"registry creates the requested scene");
        Check(scene->intensity()==intensity,"intensity is applied");
        scene->Resize(960,600);
        // Idle scenes start without transient objects and are not busy.
        Check(Objects(*scene)==0 && scene->ParticleCount()==0,"fresh scene is empty");
        // Non-ordinary keys never animate: Windows logo, Menu, modifiers, F-keys.
        for (uint32_t vk:{0x5Bu,0x5Cu,0x5Du,0x10u,0x11u,0x12u,0x7Bu,0x7Au,0x1Bu,0xADu})
            scene->Key(vk,true,false);
        Check(Objects(*scene)==0,"system and emergency keys stay silent");
        // Repeats never spawn.
        scene->Key('A',true,true);
        Check(Objects(*scene)==0,"auto-repeat stays silent");
        // Bounded under sustained input at every intensity.
        Drive(*scene,600);
        Check(Objects(*scene)<=scene->profile().maxObjects,"objects stay within the intensity bound");
        Check(scene->ParticleCount()<=Scene::particleCapacity,"particles stay within capacity");
        Check(scene->pointerX()>=0 && scene->pointerX()<=960 && scene->pointerY()>=0 && scene->pointerY()<=600,
            "pointer stays inside the scene");
        // Invalid values are ignored.
        scene->Pointer(std::numeric_limits<float>::quiet_NaN(),1);
        scene->Update(std::numeric_limits<double>::infinity());
        scene->Resize(0,-5);
        Check(scene->width()==960 && scene->height()==600,"invalid resize is ignored");
        // Everything transient settles without input; ambient motion alone is not busy.
        for (int i=0;i<240;++i) scene->Update(0.5);
        Check(!scene->Busy(),"scene settles to ambient motion");
        Check(Objects(*scene)==0 && scene->ParticleCount()==0,"transient objects expire");
    }
    // Determinism: identical input produces identical state.
    auto a=CreateScene(id,Intensity::Normal),b=CreateScene(id,Intensity::Normal);
    a->Resize(800,500); b->Resize(800,500);
    Drive(*a,120); Drive(*b,120);
    Check(Objects(*a)==Objects(*b) && a->ParticleCount()==b->ParticleCount(),"deterministic object counts");
    bool same=true;
    for (size_t i=0;i<Scene::particleCapacity;++i) {
        const auto& p=a->particles()[i]; const auto& q=b->particles()[i];
        same=same && p.active==q.active && p.x==q.x && p.y==q.y;
    }
    Check(same,"deterministic particle state");
    // Seed provides still content for previews.
    auto seeded=CreateScene(id,Intensity::Gentle);
    seeded->Resize(960,600); seeded->Seed();
    Check(Objects(*seeded)>0,"seed provides preview content");
    // Resizing rescales the pointer proportionally.
    seeded->Pointer(480,300);
    seeded->Resize(480,300);
    Check(seeded->pointerX()==240 && seeded->pointerY()==150,"resize rescales pointer");
    // Intensity ordering: livelier presets allow more and faster objects.
    Check(Profile(Intensity::Gentle).maxObjects<Profile(Intensity::Normal).maxObjects &&
          Profile(Intensity::Normal).maxObjects<Profile(Intensity::Lively).maxObjects,"intensity object bounds increase");
    Check(Profile(Intensity::Gentle).spawnInterval>Profile(Intensity::Lively).spawnInterval,"gentle spawns slower");
}
}
int main() {
    for (unsigned id=0;id<sceneCount;++id) Generic(static_cast<SceneId>(id));
    Check(ClampScene(7)==SceneId::BalloonGarden && ClampScene(2)==SceneId::OceanWorld,"scene clamp");
    Check(ClampIntensity(9)==Intensity::Gentle && ClampIntensity(1)==Intensity::Normal,"intensity clamp");
    // Balloon specifics: click pops, Gentle default.
    BalloonGarden garden;
    Check(garden.intensity()==Intensity::Gentle,"Gentle is the default intensity");
    garden.Resize(800,600);
    Check(garden.Spawn(400,300),"spawn");
    Check(!garden.Spawn(400,300),"spawn interval enforced");
    garden.Pointer(400,300,false,false); garden.Click(1);
    Check(garden.ParticleCount()>0,"click pops the balloon under the pointer");
    garden.Update(BalloonGarden::popSeconds+0.05);
    Check(garden.BalloonCount()==0,"popped balloon is removed after its short pop");
    if (failures) std::cerr<<failures<<" scene checks failed\n";
    return failures?1:0;
}
