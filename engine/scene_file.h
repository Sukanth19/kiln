#pragma once
#include "math.h"
#include <istream>
#include <map>
#include <string>
#include <vector>

namespace kiln {

/// One line of a scene file: `kind x y z key=value key=value ...`
/// The engine only parses. The game decides what each kind means.
struct EntityDesc {
    std::string kind;
    Vec3 position;
    std::map<std::string, std::string> values;
    int line = 0;

    bool has(const std::string& key) const { return values.contains(key); }
    float number(const std::string& key, float fallback) const;
    Vec3 vec3(const std::string& key, Vec3 fallback) const;  // key=1,2,3
};

/// Both throw std::runtime_error naming the line that is wrong.
std::vector<EntityDesc> parseScene(std::istream& in);
std::vector<EntityDesc> loadScene(const std::string& path);

}  // namespace kiln
