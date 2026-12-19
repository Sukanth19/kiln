#pragma once
#include <string>
#include <vector>

namespace kiln {

/// A folder with a project.kiln file, scenes/ and meshes/.
struct Project {
    std::string folder;
    std::string name;
    std::string game;   // id of the game type that runs its scenes
    std::string start;  // first scene

    std::string scenePath(const std::string& scene) const { return folder + "/scenes/" + scene + ".scene"; }
    /// Names without extension, sorted. This is also the order of the levels.
    std::vector<std::string> scenes() const;
    std::vector<std::string> meshes() const;
    void save() const;

    /// These throw std::runtime_error.
    static Project load(const std::string& folder);
    /// Makes the folder, the project file and a first scene.
    static Project create(const std::string& parent, const std::string& name, const std::string& game,
                          const std::string& firstScene);
    /// Every project directly inside a folder, sorted by name. Broken ones are
    /// skipped and described in `problems`.
    static std::vector<Project> list(const std::string& parent, std::vector<std::string>& problems);
};

/// Names become file names and words in text files: letters, digits, - and _.
bool validName(const std::string& name);

}  // namespace kiln
