#pragma once
#include "balloon_garden.h"
#include "animal_forest.h"
#include "ocean_world.h"
#include <memory>

namespace kidlock {
// Lazy loading: only the scene that is shown is constructed; nothing is preloaded.
inline SceneId ClampScene(unsigned value) noexcept {
    return value<sceneCount?static_cast<SceneId>(value):SceneId::BalloonGarden;
}
inline Intensity ClampIntensity(unsigned value) noexcept {
    return value<static_cast<unsigned>(Intensity::Count)?static_cast<Intensity>(value):Intensity::Gentle;
}
inline std::unique_ptr<Scene> CreateScene(SceneId id,SceneConfig config={}) {
    switch (id) {
    case SceneId::AnimalForest: return std::make_unique<AnimalForest>(config);
    case SceneId::OceanWorld: return std::make_unique<OceanWorld>(config);
    default: return std::make_unique<BalloonGarden>(config);
    }
}
inline std::unique_ptr<Scene> CreateScene(SceneId id,Intensity intensity) {
    return CreateScene(id,SceneConfig{intensity,AgeProfile::Baby});
}
}
