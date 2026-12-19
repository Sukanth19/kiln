#pragma once
#include "audio.h"
#include "level.h"
#include "renderer.h"
#include <map>
#include <string>

namespace kiln {

/// Rgba bytes, top row first.
struct Picture {
    int width, height;
    std::vector<unsigned char> pixels;
};

/// The files of one project. Loads each one once and hands out the same handle
/// afterwards.
class Assets : public AssetSource {
public:
    Assets(std::string root, Renderer& renderer);
    ~Assets() override;
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;
    /// "cube" and "sphere" are built in, other names load meshes/<name>.obj.
    MeshHandle mesh(const std::string& name) override;
    /// Loads textures/<name>.png.
    TextureHandle texture(const std::string& name) override;
    /// Loads sounds/<name>.wav.
    std::shared_ptr<const Sound> sound(const std::string& name);
    static Picture loadPicture(const std::string& file);

private:
    std::string root_;
    Renderer& renderer_;
    std::map<std::string, MeshHandle> meshes_;
    std::map<std::string, TextureHandle> textures_;
    std::map<std::string, std::shared_ptr<const Sound>> sounds_;
};

}  // namespace kiln
