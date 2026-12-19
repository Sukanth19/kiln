#include "prefab.h"
#include <cmath>
#include <map>
#include <stdexcept>

namespace kiln {
namespace {
constexpr int kMaxDepth = 8;
constexpr size_t kMaxEntities = 20000;  // a few nested prefabs multiply quickly

void expandInto(Expanded& out, const EntityDesc& d, int owner, int depth, const PrefabSource& load) {
    if (d.kind != "prefab") {
        if (out.entities.size() >= kMaxEntities) throw std::runtime_error("the prefabs make too many entities");
        out.entities.push_back(d);
        out.owner.push_back(owner);
        return;
    }
    if (depth >= kMaxDepth) throw std::runtime_error("the prefab " + *d.find("prefab") + " contains itself, or too many others");
    for (const EntityDesc& inner : unpack(d, load)) expandInto(out, inner, owner, depth + 1, load);
}
}  // namespace

void place(EntityDesc& d, Vec3 offset, Quat turn) {
    d.position = offset + rotate(turn, d.position);
    for (const char* key : {"to", "look"})
        if (d.has(key)) d.set(key, formatVec3(offset + rotate(turn, d.vec3(key, {}))));
    if (std::fabs(turn.w) < 0.9999999f) d.set("rotation", formatVec3(toDegrees(turn * fromDegrees(d.vec3("rotation", {})))));
}

std::vector<EntityDesc> unpack(const EntityDesc& instance, const PrefabSource& load) {
    const std::string* prefab = instance.find("prefab");
    if (!prefab) throw std::runtime_error("line " + std::to_string(instance.line) + ": which prefab? it needs prefab=name");
    std::vector<EntityDesc> out = load(*prefab);
    const Quat turn = fromDegrees(instance.vec3("rotation", {}));
    for (EntityDesc& d : out) {
        place(d, instance.position, turn);
        d.line = instance.line;  // so that errors name the line in the scene
    }
    if (const std::string* name = instance.find("name"); name && !out.empty()) out[0].set("name", *name);
    return out;
}

Expanded expand(const std::vector<EntityDesc>& scene, const PrefabSource& load) {
    std::map<std::string, std::vector<EntityDesc>> read;
    auto once = [&](const std::string& name) {
        auto it = read.find(name);
        if (it == read.end()) it = read.emplace(name, load(name)).first;
        return it->second;
    };
    Expanded out;
    for (size_t i = 0; i < scene.size(); ++i) expandInto(out, scene[i], int(i), 0, once);
    return out;
}

}  // namespace kiln
