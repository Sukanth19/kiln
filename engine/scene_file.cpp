#include "scene_file.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace kiln {
namespace {
[[noreturn]] void fail(int line, const std::string& what) {
    throw std::runtime_error("line " + std::to_string(line) + ": " + what);
}
}  // namespace

float EntityDesc::number(const std::string& key, float fallback) const {
    auto it = values.find(key);
    if (it == values.end()) return fallback;
    std::istringstream in(it->second);
    float v;
    if (!(in >> v) || !(in >> std::ws).eof()) fail(line, key + " should be a number, got '" + it->second + "'");
    return v;
}

Vec3 EntityDesc::vec3(const std::string& key, Vec3 fallback) const {
    auto it = values.find(key);
    if (it == values.end()) return fallback;
    std::istringstream in(it->second);
    Vec3 v;
    char c1 = 0, c2 = 0;
    if (!(in >> v.x >> c1 >> v.y >> c2 >> v.z) || c1 != ',' || c2 != ',' || !(in >> std::ws).eof())
        fail(line, key + " should look like 1,2,3, got '" + it->second + "'");
    return v;
}

std::vector<EntityDesc> parseScene(std::istream& in) {
    std::vector<EntityDesc> out;
    std::string text;
    for (int line = 1; std::getline(in, text); ++line) {
        std::istringstream words(text.substr(0, text.find('#')));
        EntityDesc d;
        d.line = line;
        if (!(words >> d.kind)) continue;
        if (!(words >> d.position.x >> d.position.y >> d.position.z)) fail(line, d.kind + " needs a position: x y z");
        for (std::string pair; words >> pair;) {
            size_t eq = pair.find('=');
            if (eq == std::string::npos || eq == 0) fail(line, "expected key=value, got '" + pair + "'");
            d.values[pair.substr(0, eq)] = pair.substr(eq + 1);
        }
        out.push_back(std::move(d));
    }
    return out;
}

std::vector<EntityDesc> loadScene(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open scene " + path);
    try {
        return parseScene(in);
    } catch (const std::exception& e) {
        throw std::runtime_error(path + ", " + e.what());
    }
}

}  // namespace kiln
