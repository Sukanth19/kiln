#include "project.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace kiln {
namespace {

std::vector<std::string> stems(const std::string& folder, const std::string& extension) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const fs::directory_entry& f : fs::directory_iterator(folder, ec))
        if (f.path().extension() == extension) out.push_back(f.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

}  // namespace

bool validName(const std::string& name) {
    return !name.empty() && name.size() <= 40 && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-' || c == '_';
    });
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    return {std::istreambuf_iterator<char>(in), {}};
}

void writeText(const std::string& path, const std::string& text) {
    const std::string temporary = path + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary);
        out << text;
        out.close();
        if (!out) throw std::runtime_error("cannot write " + temporary);
    }
    std::error_code ec;
    fs::rename(temporary, path, ec);
    if (ec) throw std::runtime_error("cannot save " + path + ": " + ec.message());
}

std::vector<std::string> Project::scenes() const { return stems(folder + "/scenes", ".scene"); }
std::vector<std::string> Project::scripts() const { return stems(folder + "/scripts", ".lua"); }
std::vector<std::string> Project::textures() const { return stems(folder + "/textures", ".png"); }
std::vector<std::string> Project::meshes() const { return stems(folder + "/meshes", ".obj"); }

Project Project::load(const std::string& folder) {
    const std::string file = folder + "/project.kiln";
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot open " + file);
    Project p;
    p.folder = folder;
    std::string text;
    for (int line = 1; std::getline(in, text); ++line) {
        text = trim(text.substr(0, text.find('#')));
        if (text.empty()) continue;
        size_t eq = text.find('=');
        std::string key = trim(text.substr(0, eq));
        std::string* target = key == "name" ? &p.name : key == "game" ? &p.game : key == "start" ? &p.start : nullptr;
        if (eq == std::string::npos || !target)
            throw std::runtime_error(file + ", line " + std::to_string(line) + ": expected name, game or start = value");
        *target = trim(text.substr(eq + 1));
    }
    if (p.name.empty() || p.game.empty()) throw std::runtime_error(file + " needs a name and a game");
    return p;
}

void Project::save() const {
    std::ofstream out(folder + "/project.kiln");
    out << "name = " << name << "\ngame = " << game << "\nstart = " << start << "\n";
    out.close();
    if (!out) throw std::runtime_error("cannot write " + folder + "/project.kiln");
}

Project Project::create(const std::string& parent, const std::string& name, const std::string& game,
                        const std::string& firstScene) {
    if (!validName(name)) throw std::runtime_error("use letters, digits, - and _ for the name");
    Project p{parent + "/" + name, name, game, "main"};
    if (fs::exists(p.folder)) throw std::runtime_error("there already is a folder called " + name);
    fs::create_directories(p.folder + "/scenes");
    fs::create_directories(p.folder + "/meshes");
    fs::create_directories(p.folder + "/textures");
    fs::create_directories(p.folder + "/sounds");
    fs::create_directories(p.folder + "/scripts");
    writeText(p.scenePath(p.start), firstScene);
    p.save();
    return p;
}

std::vector<Project> Project::list(const std::string& parent, std::vector<std::string>& problems) {
    std::vector<Project> out;
    std::error_code ec;
    for (const fs::directory_entry& f : fs::directory_iterator(parent, ec)) {
        if (!fs::exists(f.path() / "project.kiln")) continue;
        try {
            out.push_back(load(f.path().string()));
        } catch (const std::exception& e) {
            problems.push_back(e.what());
        }
    }
    if (ec) problems.push_back("cannot read " + parent + ": " + ec.message());
    std::sort(out.begin(), out.end(), [](const Project& a, const Project& b) { return a.name < b.name; });
    return out;
}

}  // namespace kiln
