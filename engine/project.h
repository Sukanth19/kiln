#pragma once
#include "prefab.h"
#include <filesystem>
#include <string>
#include <vector>

namespace kiln {

/// A folder with a project.kiln file, scenes/, meshes/, textures/, sounds/ and scripts/.
struct Project {
    std::string folder;
    std::string name;
    std::string game;   // id of the game type that runs its scenes
    std::string start;  // first scene
    bool sample = false;  // came with kiln, so it cannot be deleted or renamed

    std::string scenePath(const std::string& scene) const { return folder + "/scenes/" + scene + ".scene"; }
    /// Names without extension, sorted. This is also the order of the levels.
    std::vector<std::string> scenes() const;
    std::vector<std::string> meshes() const;
    std::string scriptPath(const std::string& script) const { return folder + "/scripts/" + script + ".lua"; }
    std::vector<std::string> scripts() const;
    std::vector<std::string> textures() const;
    std::string prefabPath(const std::string& prefab) const { return folder + "/prefabs/" + prefab + ".scene"; }
    std::vector<std::string> prefabs() const;
    /// The lines of a scene with all prefabs filled in. Throws std::runtime_error.
    std::vector<EntityDesc> scene(const std::string& which) const;
    std::vector<EntityDesc> prefab(const std::string& which) const;
    void save() const;
    /// When something in it was last saved.
    std::filesystem::file_time_type changed() const;

    /// Moves the folder to the trash of the desktop. In a browser, where there
    /// is none, it is gone. Both throw for samples, and like the ones below.
    void remove() const;
    void rename(const std::string& to);
    /// A copy next to it that is not a sample. Returns it.
    Project copy() const;

    /// These throw std::runtime_error.
    static Project load(const std::string& folder);
    /// Makes the folders, the project file and a first scene.
    static Project create(const std::string& parent, const std::string& name, const std::string& game,
                          const std::string& firstScene);
    /// Every project directly inside a folder, sorted by name. Broken ones are
    /// skipped and described in `problems`.
    static std::vector<Project> list(const std::string& parent, std::vector<std::string>& problems);
};

/// The whole file. Throws std::runtime_error.
std::string readText(const std::string& path);
/// Goes through a temporary file, so a failed save never harms the old one.
void writeText(const std::string& path, const std::string& text);

/// Names become file names and words in text files: letters, digits, - and _.
bool validName(const std::string& name);

}  // namespace kiln
