#pragma once
#include "renderer.h"
#include <map>
#include <string>

namespace kiln {

/// The files of one project. Loads each mesh once and hands out the same handle afterwards.
class Assets {
public:
    Assets(std::string root, Renderer& renderer);
    ~Assets();
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;
    /// "cube" and "sphere" are built in, other names load meshes/<name>.obj.
    MeshHandle mesh(const std::string& name);

private:
    std::string root_;
    Renderer& renderer_;
    std::map<std::string, MeshHandle> meshes_;
};

}  // namespace kiln
