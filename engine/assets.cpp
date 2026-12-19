#include "assets.h"
#include <fstream>
#include <stdexcept>

namespace kiln {

Assets::Assets(std::string root, Renderer& renderer) : root_(std::move(root)), renderer_(renderer) {
    meshes_["cube"] = renderer_.createMesh(makeCube());
    meshes_["sphere"] = renderer_.createMesh(makeSphere());
}

Assets::~Assets() {
    for (const auto& [name, handle] : meshes_) renderer_.destroyMesh(handle);
}

MeshHandle Assets::mesh(const std::string& name) {
    if (auto it = meshes_.find(name); it != meshes_.end()) return it->second;
    std::string file = root_ + "/meshes/" + name + ".obj";
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot open mesh " + file);
    try {
        return meshes_[name] = renderer_.createMesh(parseObj(in));
    } catch (const std::exception& e) {
        throw std::runtime_error(file + ", " + e.what());
    }
}

}  // namespace kiln
