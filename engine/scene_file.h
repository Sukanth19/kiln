#pragma once
#include "vec_math.h"
#include <istream>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace kiln {

/// One line of a scene file: `kind x y z key=value key=value ...`
/// The engine only parses. Levels and games decide what each kind means.
struct EntityDesc {
    std::string kind;
    Vec3 position;
    std::vector<std::pair<std::string, std::string>> values;  // in file order
    std::string comment;  // whole comment and blank lines above this one
    std::string note;     // comment at the end of the line
    int line = 0;

    bool has(const std::string& key) const { return find(key) != nullptr; }
    const std::string* find(const std::string& key) const;
    float number(const std::string& key, float fallback) const;
    Vec3 vec3(const std::string& key, Vec3 fallback) const;  // key=1,2,3
    void set(const std::string& key, std::string value);
    void erase(const std::string& key);
    /// Same content, wherever it is in the file.
    bool operator==(const EntityDesc& o) const {
        return kind == o.kind && position == o.position && values == o.values && comment == o.comment && note == o.note;
    }
};

/// Short text for a number, at most three decimals: 2, 0.5, -1.125
std::string formatNumber(float v);
std::string formatVec3(Vec3 v);

/// These throw std::runtime_error naming the line or file that is wrong.
std::vector<EntityDesc> parseScene(std::istream& in);
std::vector<EntityDesc> loadScene(const std::string& path);
void writeScene(std::ostream& out, const std::vector<EntityDesc>& scene);
/// Goes through a temporary file, so a failed save never harms the old one.
void saveScene(const std::string& path, const std::vector<EntityDesc>& scene);

}  // namespace kiln
