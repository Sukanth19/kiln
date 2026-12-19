#include "assets.h"
#include <SDL3/SDL.h>
#include <fstream>
#include <stdexcept>

namespace kiln {

Assets::Assets(std::string root, Renderer& renderer) : root_(std::move(root)), renderer_(renderer) {
    meshes_["cube"] = renderer_.createMesh(makeCube());
    meshes_["sphere"] = renderer_.createMesh(makeSphere());
}

Assets::~Assets() {
    for (const auto& [name, handle] : meshes_) renderer_.destroyMesh(handle);
    for (const auto& [name, handle] : textures_) renderer_.destroyTexture(handle);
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

std::shared_ptr<const Sound> Assets::sound(const std::string& name) {
    if (auto it = sounds_.find(name); it != sounds_.end()) return it->second;
    return sounds_[name] = Audio::loadWav(root_ + "/sounds/" + name + ".wav");
}

TextureHandle Assets::texture(const std::string& name) {
    if (auto it = textures_.find(name); it != textures_.end()) return it->second;
    std::string file = root_ + "/textures/" + name + ".png";
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> raw(SDL_LoadSurface(file.c_str()), SDL_DestroySurface);
    if (!raw) throw std::runtime_error("cannot load texture " + file + ": " + SDL_GetError());
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> rgba(
        SDL_ConvertSurface(raw.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if (!rgba) throw std::runtime_error("cannot convert texture " + file + ": " + SDL_GetError());
    // Rows can have padding at the end.
    const int w = rgba->w, h = rgba->h;
    std::vector<unsigned char> pixels(size_t(w) * size_t(h) * 4);
    for (int y = 0; y < h; ++y)
        SDL_memcpy(&pixels[size_t(y) * size_t(w) * 4], static_cast<char*>(rgba->pixels) + y * rgba->pitch, size_t(w) * 4);
    return textures_[name] = renderer_.createTexture(w, h, pixels.data());
}

}  // namespace kiln
