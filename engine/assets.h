#pragma once
#include "renderer.h"
#include <map>
#include <string>

namespace kiln {

/// Loads each mesh once and hands out the same handle afterwards.
class Assets {
public:
    Assets(std::string root, Renderer& renderer);
    /// "cube" and "sphere" are built in, other names load meshes/<name>.obj.
    MeshHandle mesh(const std::string& name);
    std::string path(const std::string& relative) const { return root_ + "/" + relative; }

private:
    std::string root_;
    Renderer& renderer_;
    std::map<std::string, MeshHandle> meshes_;
};

}  // namespace kiln
