#include "scene_file.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace kiln {
namespace {
[[noreturn]] void fail(int line, const std::string& what) {
    throw std::runtime_error("line " + std::to_string(line) + ": " + what);
}
}  // namespace

const std::string* EntityDesc::find(const std::string& key) const {
    for (const auto& [k, v] : values)
        if (k == key) return &v;
    return nullptr;
}

void EntityDesc::set(const std::string& key, std::string value) {
    for (auto& [k, v] : values)
        if (k == key) {
            v = std::move(value);
            return;
        }
    values.emplace_back(key, std::move(value));
}

void EntityDesc::erase(const std::string& key) {
    std::erase_if(values, [&](const auto& pair) { return pair.first == key; });
}

float EntityDesc::number(const std::string& key, float fallback) const {
    const std::string* text = find(key);
    if (!text) return fallback;
    std::istringstream in(*text);
    float v;
    if (!(in >> v) || !(in >> std::ws).eof()) fail(line, key + " should be a number, got '" + *text + "'");
    return v;
}

Vec3 EntityDesc::vec3(const std::string& key, Vec3 fallback) const {
    const std::string* text = find(key);
    if (!text) return fallback;
    std::istringstream in(*text);
    Vec3 v;
    char c1 = 0, c2 = 0;
    if (!(in >> v.x >> c1 >> v.y >> c2 >> v.z) || c1 != ',' || c2 != ',' || !(in >> std::ws).eof())
        fail(line, key + " should look like 1,2,3, got '" + *text + "'");
    return v;
}

std::string formatNumber(float v) {
    char text[64];
    std::snprintf(text, sizeof text, "%.3f", double(v));
    std::string s = text;
    s.erase(s.find_last_not_of('0') + 1);
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

std::string formatVec3(Vec3 v) { return formatNumber(v.x) + "," + formatNumber(v.y) + "," + formatNumber(v.z); }

std::vector<EntityDesc> parseScene(std::istream& in) {
    std::vector<EntityDesc> out;
    std::string text, comment;
    for (int line = 1; std::getline(in, text); ++line) {
        if (!text.empty() && text.back() == '\r') text.pop_back();
        size_t hash = text.find('#');
        std::istringstream words(text.substr(0, hash));
        EntityDesc d;
        d.line = line;
        if (!(words >> d.kind)) {
            comment += text + "\n";
            continue;
        }
        if (hash != std::string::npos) d.note = text.substr(hash);
        d.comment = std::move(comment);
        comment.clear();
        if (!(words >> d.position.x >> d.position.y >> d.position.z)) fail(line, d.kind + " needs a position: x y z");
        for (std::string pair; words >> pair;) {
            size_t eq = pair.find('=');
            if (eq == std::string::npos || eq == 0) fail(line, "expected key=value, got '" + pair + "'");
            d.set(pair.substr(0, eq), pair.substr(eq + 1));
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

void writeScene(std::ostream& out, const std::vector<EntityDesc>& scene) {
    for (const EntityDesc& d : scene) {
        out << d.comment << d.kind << ' ' << formatNumber(d.position.x) << ' ' << formatNumber(d.position.y) << ' '
            << formatNumber(d.position.z);
        for (const auto& [key, value] : d.values) out << ' ' << key << '=' << value;
        if (!d.note.empty()) out << "  " << d.note;
        out << '\n';
    }
}

void saveScene(const std::string& path, const std::vector<EntityDesc>& scene) {
    const std::string temporary = path + ".tmp";
    {
        std::ofstream out(temporary);
        writeScene(out, scene);
        out.close();
        if (!out) throw std::runtime_error("cannot write " + temporary);
    }
    std::error_code ec;
    std::filesystem::rename(temporary, path, ec);
    if (ec) throw std::runtime_error("cannot save " + path + ": " + ec.message());
}

}  // namespace kiln
