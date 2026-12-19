#pragma once
#include "components.h"
#include "mesh_data.h"
#include <memory>
#include <string>
#include <vector>

namespace kiln {

struct Camera {
    Vec3 position{0, 5, 10};
    Vec3 target;
    float fovY = radians(60);
};

struct FrameStats {
    int drawCalls = 0;
    int instances = 0;
};

/// What to draw, with no opengl in sight. Everything gl lives in
/// renderer_gl.cpp, so another backend only has to replace that file.
class Renderer {
public:
    /// Needs a current gl context. Throws std::runtime_error on failure.
    explicit Renderer(std::string shaderDir);
    ~Renderer();

    MeshHandle createMesh(const MeshData& data);
    /// Recompiles shaders whose files changed. Keeps the old ones on errors.
    void reloadChangedShaders();

    void beginFrame(int width, int height, const Camera& camera);
    void draw(MeshHandle mesh, const Mat4& model, const Material& material);
    void light(Vec3 position, const PointLight& light);
    /// Screen space, in pixels from the top left. Text is upper case ascii.
    void rect(float x, float y, float w, float h, Vec3 color, float alpha = 1);
    void text(float x, float y, float pixel, const std::string& s, Vec3 color);
    static float textWidth(const std::string& s, float pixel) { return (float(s.size()) * 6 - 1) * pixel; }
    void endFrame();

    FrameStats stats() const;
    /// Bottom-up rgb rows of the frame that was just drawn.
    std::vector<unsigned char> readPixels(int width, int height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace kiln
