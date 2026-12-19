#pragma once
#include "scene_file.h"
#include <functional>
#include <string>
#include <vector>

namespace kiln {

/// A prefab is a small scene that others place with `prefab x y z prefab=name`.
/// Levels never see that line: it is replaced by what is in the prefab first.

/// The lines of a prefab by name. Throws std::runtime_error if there is none.
using PrefabSource = std::function<std::vector<EntityDesc>(const std::string&)>;

/// Turns an entity around 0,0,0 and then moves it, with the points it knows.
void place(EntityDesc& d, Vec3 offset, Quat turn);

/// What one `prefab` line stands for. Prefabs inside it stay as they are.
std::vector<EntityDesc> unpack(const EntityDesc& instance, const PrefabSource& load);

struct Expanded {
    std::vector<EntityDesc> entities;
    std::vector<int> owner;  // the line of the scene that each one came from
};
/// Replaces every prefab, also those inside of others. Throws std::runtime_error.
Expanded expand(const std::vector<EntityDesc>& scene, const PrefabSource& load);

}  // namespace kiln
