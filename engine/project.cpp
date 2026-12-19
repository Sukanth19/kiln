#include "project.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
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

#ifndef __EMSCRIPTEN__
/// Follows the freedesktop.org trash specification, so file managers show it
/// and can put it back.
void moveToTrash(const fs::path& folder) {
    const char *data = std::getenv("XDG_DATA_HOME"), *home = std::getenv("HOME");
    if ((!data || !*data) && (!home || !*home)) throw std::runtime_error("cannot find the trash, nothing was deleted");
    const fs::path trash = (data && *data ? fs::path(data) : fs::path(home) / ".local/share") / "Trash";
    fs::create_directories(trash / "files");
    fs::create_directories(trash / "info");
    std::string name = folder.filename().string();
    for (int i = 2; fs::exists(fs::symlink_status(trash / "files" / name)) || fs::exists(trash / "info" / (name + ".trashinfo")); ++i)
        name = folder.filename().string() + "-" + std::to_string(i);

    std::string path;  // written like in a url
    for (unsigned char c : fs::absolute(folder).lexically_normal().string()) {
        const char* hex = "0123456789ABCDEF";
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.') path += char(c);
        else path += {'%', hex[c >> 4], hex[c & 15]};
    }
    char date[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S", std::localtime(&now));
    const fs::path info = trash / "info" / (name + ".trashinfo"), target = trash / "files" / name;
    writeText(info.string(), "[Trash Info]\nPath=" + path + "\nDeletionDate=" + date + "\n");

    std::error_code ec;
    fs::rename(folder, target, ec);
    if (ec) {  // on another disk: copy first, and only then take it away
        fs::copy(folder, target, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
        if (ec) {
            std::error_code ignored;
            fs::remove_all(target, ignored);
            fs::remove(info, ignored);
            throw std::runtime_error("cannot move it to the trash: " + ec.message());
        }
        fs::remove_all(folder);
    }
}
#endif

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

std::vector<std::string> Project::prefabs() const { return stems(folder + "/prefabs", ".scene"); }

std::vector<EntityDesc> Project::prefab(const std::string& which) const {
    if (!validName(which) || !fs::exists(prefabPath(which))) throw std::runtime_error("there is no prefab called " + which);
    return loadScene(prefabPath(which));
}

std::vector<EntityDesc> Project::scene(const std::string& which) const {
    return expand(loadScene(scenePath(which)), [this](const std::string& p) { return prefab(p); }).entities;
}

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
        if (key == "sample") {
            p.sample = true;
            continue;
        }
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
    out << "name = " << name << "\ngame = " << game << "\nstart = " << start << "\n" << (sample ? "sample = yes\n" : "");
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

fs::file_time_type Project::changed() const {
    std::error_code ec;
    fs::file_time_type last = fs::last_write_time(folder + "/project.kiln", ec);
    if (ec) last = fs::file_time_type::min();
    for (const char* part : {"/scenes", "/prefabs", "/scripts"})
        for (const fs::directory_entry& f : fs::directory_iterator(folder + part, ec))
            if (const auto time = f.last_write_time(ec); !ec) last = std::max(last, time);
    return last;
}

void Project::remove() const {
    load(folder);  // throws if it is not a project
    if (sample) throw std::runtime_error(name + " is a sample, it cannot be deleted");
#ifdef __EMSCRIPTEN__
    fs::remove_all(folder);
#else
    moveToTrash(folder);
#endif
}

void Project::rename(const std::string& to) {
    if (sample) throw std::runtime_error(name + " is a sample, it cannot be renamed");
    if (!validName(to)) throw std::runtime_error("use letters, digits, - and _ for the name");
    const std::string target = (fs::path(folder).parent_path() / to).string();
    if (fs::exists(target)) throw std::runtime_error("there already is a folder called " + to);
    fs::rename(folder, target);
    folder = target;
    name = to;
    save();
}

Project Project::copy() const {
    const fs::path parent = fs::path(folder).parent_path();
    const std::string base = name + "-copy";
    Project p = *this;
    p.name = base;
    for (int i = 2; fs::exists(parent / p.name); ++i) p.name = base + "-" + std::to_string(i);
    if (!validName(p.name)) throw std::runtime_error("the name of the copy would be too long");
    p.folder = (parent / p.name).string();
    p.sample = false;
    fs::copy(folder, p.folder, fs::copy_options::recursive);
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
