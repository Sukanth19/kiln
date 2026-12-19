#include "renderer.h"
#include <SDL3/SDL.h>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>  // webgl 2, linked directly
#else
#include <GL/glcorearb.h>

// Opengl functions have to be looked up at runtime. This list is the loader.
#define KILN_GL(X) \
    X(ActiveTexture, ACTIVETEXTURE) X(AttachShader, ATTACHSHADER) X(BindBuffer, BINDBUFFER) \
    X(BindFramebuffer, BINDFRAMEBUFFER) X(BindRenderbuffer, BINDRENDERBUFFER) \
    X(BlitFramebuffer, BLITFRAMEBUFFER) X(ClearColor, CLEARCOLOR) X(DeleteRenderbuffers, DELETERENDERBUFFERS) \
    X(FramebufferRenderbuffer, FRAMEBUFFERRENDERBUFFER) X(GenRenderbuffers, GENRENDERBUFFERS) \
    X(RenderbufferStorageMultisample, RENDERBUFFERSTORAGEMULTISAMPLE) X(BindTexture, BINDTEXTURE) X(BindVertexArray, BINDVERTEXARRAY) \
    X(BlendFunc, BLENDFUNC) X(BlendFuncSeparate, BLENDFUNCSEPARATE) X(BufferData, BUFFERDATA) X(CheckFramebufferStatus, CHECKFRAMEBUFFERSTATUS) \
    X(Clear, CLEAR) X(CompileShader, COMPILESHADER) X(CreateProgram, CREATEPROGRAM) \
    X(CreateShader, CREATESHADER) X(CullFace, CULLFACE) X(DeleteBuffers, DELETEBUFFERS) \
    X(DeleteFramebuffers, DELETEFRAMEBUFFERS) X(DeleteProgram, DELETEPROGRAM) X(DeleteShader, DELETESHADER) \
    X(DeleteTextures, DELETETEXTURES) X(DeleteVertexArrays, DELETEVERTEXARRAYS) X(DepthMask, DEPTHMASK) \
    X(Disable, DISABLE) X(DrawArrays, DRAWARRAYS) X(DrawArraysInstanced, DRAWARRAYSINSTANCED) \
    X(DrawBuffers, DRAWBUFFERS) X(Enable, ENABLE) X(EnableVertexAttribArray, ENABLEVERTEXATTRIBARRAY) \
    X(FramebufferTexture2D, FRAMEBUFFERTEXTURE2D) X(GenBuffers, GENBUFFERS) \
    X(GenFramebuffers, GENFRAMEBUFFERS) X(GenTextures, GENTEXTURES) X(GenVertexArrays, GENVERTEXARRAYS) X(GenerateMipmap, GENERATEMIPMAP) \
    X(GetProgramInfoLog, GETPROGRAMINFOLOG) X(GetProgramiv, GETPROGRAMIV) X(GetShaderInfoLog, GETSHADERINFOLOG) \
    X(GetShaderiv, GETSHADERIV) X(GetUniformLocation, GETUNIFORMLOCATION) X(LinkProgram, LINKPROGRAM) \
    X(PixelStorei, PIXELSTOREI) X(ReadBuffer, READBUFFER) X(ReadPixels, READPIXELS) \
    X(ShaderSource, SHADERSOURCE) X(TexImage2D, TEXIMAGE2D) \
    X(TexParameteri, TEXPARAMETERI) X(Uniform1f, UNIFORM1F) X(Uniform1i, UNIFORM1I) X(Uniform2f, UNIFORM2F) \
    X(Uniform3f, UNIFORM3F) X(Uniform3fv, UNIFORM3FV) X(Uniform4fv, UNIFORM4FV) \
    X(UniformMatrix4fv, UNIFORMMATRIX4FV) X(UseProgram, USEPROGRAM) X(VertexAttribDivisor, VERTEXATTRIBDIVISOR) \
    X(VertexAttribPointer, VERTEXATTRIBPOINTER) X(Viewport, VIEWPORT)
#endif

namespace kiln {
namespace {

#ifdef __EMSCRIPTEN__
void loadGl() {}
constexpr const char* kShaderHeader =
    "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2DShadow;\n#line 1\n";
#else
constexpr const char* kShaderHeader = "#version 330 core\n#line 1\n";

#define X(name, upper) PFNGL##upper##PROC gl##name = nullptr;
KILN_GL(X)
#undef X

void loadGl() {
#define X(name, upper) \
    gl##name = reinterpret_cast<PFNGL##upper##PROC>(SDL_GL_GetProcAddress("gl" #name)); \
    if (!gl##name) throw std::runtime_error("opengl function missing: gl" #name);
    KILN_GL(X)
#undef X
}
#endif

constexpr int kShadowSize = 2048;
constexpr float kShadowRange = 28.0f;  // half size of the lit area, world units
constexpr int kMaxLights = 8;          // must match scene.frag
constexpr float kGlowStrength = 0.9f;
const Vec3 kSun = normalize(Vec3{0.45f, 1.0f, 0.3f});  // direction towards the sun

// Classic 5x7 font, ascii 32 to 90. One byte per column, lowest bit on top.
constexpr unsigned char kFont[][5] = {
    {0, 0, 0, 0, 0}, {0, 0, 0x5F, 0, 0}, {0, 7, 0, 7, 0}, {0x14, 0x7F, 0x14, 0x7F, 0x14},
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, {0x23, 0x13, 8, 0x64, 0x62}, {0x36, 0x49, 0x56, 0x20, 0x50}, {0, 8, 7, 3, 0},
    {0, 0x1C, 0x22, 0x41, 0}, {0, 0x41, 0x22, 0x1C, 0}, {0x2A, 0x1C, 0x7F, 0x1C, 0x2A}, {8, 8, 0x3E, 8, 8},
    {0, 0x80, 0x70, 0x30, 0}, {8, 8, 8, 8, 8}, {0, 0, 0x60, 0x60, 0}, {0x20, 0x10, 8, 4, 2},
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0, 0x42, 0x7F, 0x40, 0}, {0x72, 0x49, 0x49, 0x49, 0x46},
    {0x21, 0x41, 0x49, 0x4D, 0x33}, {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3C, 0x4A, 0x49, 0x49, 0x31}, {0x41, 0x21, 0x11, 9, 7}, {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x46, 0x49, 0x49, 0x29, 0x1E}, {0, 0, 0x14, 0, 0}, {0, 0x40, 0x34, 0, 0}, {0, 8, 0x14, 0x22, 0x41},
    {0x14, 0x14, 0x14, 0x14, 0x14}, {0, 0x41, 0x22, 0x14, 8}, {2, 1, 0x59, 9, 6}, {0x3E, 0x41, 0x5D, 0x59, 0x4E},
    {0x7C, 0x12, 0x11, 0x12, 0x7C}, {0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22},
    {0x7F, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 0x49, 0x49, 0x49, 0x41}, {0x7F, 9, 9, 9, 1},
    {0x3E, 0x41, 0x41, 0x51, 0x73}, {0x7F, 8, 8, 8, 0x7F}, {0, 0x41, 0x7F, 0x41, 0}, {0x20, 0x40, 0x41, 0x3F, 1},
    {0x7F, 8, 0x14, 0x22, 0x41}, {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 2, 0x1C, 2, 0x7F},
    {0x7F, 4, 8, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 9, 9, 9, 6}, {0x3E, 0x41, 0x51, 0x21, 0x5E},
    {0x7F, 9, 0x19, 0x29, 0x46}, {0x26, 0x49, 0x49, 0x49, 0x32}, {3, 1, 0x7F, 1, 3},
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F},
    {0x63, 0x14, 8, 0x14, 0x63}, {3, 4, 0x78, 4, 3}, {0x61, 0x59, 0x49, 0x4D, 0x43}};

/// A vertex and fragment shader pair that can rebuild itself from disk.
class Program {
public:
    Program(std::string dir, const std::string& vert, const std::string& frag)
        : vert_(dir + "/" + vert), frag_(dir + "/" + frag) {
        stamp_ = fileTime();
        id_ = build();
    }
    ~Program() { glDeleteProgram(id_); }
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    void reloadIfChanged() {
        auto now = fileTime();
        if (now == stamp_) return;
        stamp_ = now;
        try {
            GLuint fresh = build();
            glDeleteProgram(id_);
            id_ = fresh;
            uniforms_.clear();
            SDL_Log("reloaded %s", frag_.c_str());
        } catch (const std::exception& e) {
            SDL_Log("shader reload failed, keeping the old one: %s", e.what());
        }
    }

    void use() const { glUseProgram(id_); }
    GLint operator[](const char* name) {
        auto [it, added] = uniforms_.try_emplace(name, -1);
        if (added) it->second = glGetUniformLocation(id_, name);
        return it->second;
    }

private:
    using Time = std::filesystem::file_time_type;
    std::pair<Time, Time> fileTime() const {
        std::error_code ec;  // an editor may be replacing the file right now
        return {std::filesystem::last_write_time(vert_, ec), std::filesystem::last_write_time(frag_, ec)};
    }
    static GLuint compile(GLenum type, const std::string& path) {
        std::ifstream in(path);
        if (!in) throw std::runtime_error("cannot open shader " + path);
        std::stringstream text;
        text << in.rdbuf();
        std::string source = text.str();
        const char* parts[] = {kShaderHeader, source.c_str()};  // the files are the same on every platform
        GLuint id = glCreateShader(type);
        glShaderSource(id, 2, parts, nullptr);
        glCompileShader(id);
        GLint ok = 0;
        glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048] = "";
            glGetShaderInfoLog(id, sizeof log, nullptr, log);
            glDeleteShader(id);
            throw std::runtime_error(path + ":\n" + log);
        }
        return id;
    }
    GLuint build() const {
        GLuint vs = compile(GL_VERTEX_SHADER, vert_), fs = 0;
        try {
            fs = compile(GL_FRAGMENT_SHADER, frag_);
        } catch (...) {
            glDeleteShader(vs);
            throw;
        }
        GLuint id = glCreateProgram();
        glAttachShader(id, vs);
        glAttachShader(id, fs);
        glLinkProgram(id);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(id, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048] = "";
            glGetProgramInfoLog(id, sizeof log, nullptr, log);
            glDeleteProgram(id);
            throw std::runtime_error(frag_ + " (link):\n" + log);
        }
        return id;
    }

    std::string vert_, frag_;
    std::pair<Time, Time> stamp_;
    GLuint id_ = 0;
    std::map<std::string, GLint> uniforms_;
};

struct Instance {
    Mat4 model;
    Vec3 color;
    float emissive, roughness, grid, tile;
    TextureHandle texture;  // only for sorting, not read by the shader
};
struct UiVertex {
    float x, y, r, g, b, a;
};
struct LineVertex {
    Vec3 position;
    float r, g, b, a;
};
struct ParticleVertex {
    Vec3 position;
    float radius;
    Vec3 color;
    float alpha;
};
struct GpuMesh {
    GLuint vao = 0, vertices = 0, instances = 0;
    GLsizei count = 0;
    std::vector<Instance> queue;  // filled by draw, emptied by endFrame
};
struct QueuedLight {
    Vec3 position;
    PointLight light;
};

void attribute(GLuint slot, int size, size_t stride, size_t offset, bool perInstance = false) {
    glEnableVertexAttribArray(slot);
    glVertexAttribPointer(slot, size, GL_FLOAT, GL_FALSE, GLsizei(stride), reinterpret_cast<void*>(offset));
    if (perInstance) glVertexAttribDivisor(slot, 1);
}

}  // namespace

struct Renderer::Impl {
    Program scene, shadow, sky, ui, lines, particles, down, up, post;
    std::vector<GpuMesh> meshes;
    std::vector<QueuedLight> lights;
    std::vector<MeshHandle> freeMeshes;
    std::vector<GLuint> textures;  // the first one is white
    std::vector<TextureHandle> freeTextures;
    std::vector<UiVertex> uiVertices;
    std::vector<LineVertex> lineVertices;
    std::vector<ParticleVertex> dust, sparks;
    GLuint shadowMap = 0, shadowFbo = 0, emptyVao = 0, uiVao = 0, uiBuffer = 0, lineVao = 0, lineBuffer = 0;
    GLuint particleVao = 0, particleBuffer = 0;
    struct Target {
        GLuint fbo = 0, texture = 0;
        int width = 0, height = 0;
    };
    // The scene is drawn with 4 samples and resolved into a texture. Its alpha
    // says how much a pixel glows. The view is what the editor shows.
    GLuint msFbo = 0, msColor = 0, msDepth = 0;
    Target resolved, view;
    std::vector<Target> glow;  // each one half the size of the one before
    bool toViewport = false;
    int width = 0, height = 0;
    Camera camera;
    FrameStats stats;

    explicit Impl(const std::string& dir)
        : scene(dir, "scene.vert", "scene.frag"), shadow(dir, "shadow.vert", "shadow.frag"),
          sky(dir, "sky.vert", "sky.frag"), ui(dir, "ui.vert", "ui.frag"),
          lines(dir, "line.vert", "ui.frag"), particles(dir, "particle.vert", "particle.frag"),
          down(dir, "post.vert", "glow_down.frag"), up(dir, "post.vert", "glow_up.frag"),
          post(dir, "post.vert", "post.frag") {
        const unsigned char white[] = {255, 255, 255, 255};
        textures.push_back(upload(1, 1, white));
        glGenVertexArrays(1, &emptyVao);

        glGenVertexArrays(1, &uiVao);
        glGenBuffers(1, &uiBuffer);
        glBindVertexArray(uiVao);
        glBindBuffer(GL_ARRAY_BUFFER, uiBuffer);
        attribute(0, 2, sizeof(UiVertex), 0);
        attribute(1, 4, sizeof(UiVertex), offsetof(UiVertex, r));

        glGenVertexArrays(1, &lineVao);
        glGenBuffers(1, &lineBuffer);
        glBindVertexArray(lineVao);
        glBindBuffer(GL_ARRAY_BUFFER, lineBuffer);
        attribute(0, 3, sizeof(LineVertex), 0);
        attribute(1, 4, sizeof(LineVertex), offsetof(LineVertex, r));

        glGenVertexArrays(1, &particleVao);
        glGenBuffers(1, &particleBuffer);
        glBindVertexArray(particleVao);
        glBindBuffer(GL_ARRAY_BUFFER, particleBuffer);

        glGenTextures(1, &shadowMap);
        glBindTexture(GL_TEXTURE_2D, shadowMap);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_INT, nullptr);
        // Linear plus compare mode makes the gpu blend four shadow tests per sample.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &shadowFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMap, 0);
        const GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("shadow framebuffer is incomplete");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    ~Impl() {
        for (GpuMesh& m : meshes) free(m);
        for (GLuint t : textures) glDeleteTextures(1, &t);
        freeTargets();
        glDeleteBuffers(1, &particleBuffer);
        glDeleteVertexArrays(1, &particleVao);
        glDeleteBuffers(1, &lineBuffer);
        glDeleteVertexArrays(1, &lineVao);
        glDeleteBuffers(1, &uiBuffer);
        glDeleteVertexArrays(1, &uiVao);
        glDeleteVertexArrays(1, &emptyVao);
        glDeleteFramebuffers(1, &shadowFbo);
        glDeleteTextures(1, &shadowMap);
    }

    static GLuint upload(int w, int h, const unsigned char* pixels) {
        GLuint id = 0;
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        // The gpu turns srgb into linear colours when it reads this format.
        glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        return id;
    }

    static void free(GpuMesh& m) {
        glDeleteBuffers(1, &m.vertices);
        glDeleteBuffers(1, &m.instances);
        glDeleteVertexArrays(1, &m.vao);
        m = {};
    }

    static void free(Target& t) {
        glDeleteFramebuffers(1, &t.fbo);
        glDeleteTextures(1, &t.texture);
        t = {};
    }

    void freeTargets() {
        glDeleteFramebuffers(1, &msFbo);
        glDeleteRenderbuffers(1, &msColor);
        glDeleteRenderbuffers(1, &msDepth);
        free(resolved);
        free(view);
        for (Target& t : glow) free(t);
        glow.clear();
    }

    static Target makeTarget(int w, int h, GLint format, GLenum type) {
        Target t{0, 0, w, h};
        glGenTextures(1, &t.texture);
        glBindTexture(GL_TEXTURE_2D, t.texture);
        glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &t.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture, 0);
        checkTarget();
        return t;
    }
    static void checkTarget() {
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("a framebuffer is incomplete");
    }

    void resizeTargets(int w, int h) {
        if (w == resolved.width && h == resolved.height) return;
        freeTargets();
        auto storage = [&](GLuint& id, GLenum format, GLenum attachment) {
            glGenRenderbuffers(1, &id);
            glBindRenderbuffer(GL_RENDERBUFFER, id);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, format, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER, id);
        };
        glGenFramebuffers(1, &msFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
        storage(msColor, GL_RGBA8, GL_COLOR_ATTACHMENT0);
        storage(msDepth, GL_DEPTH_COMPONENT24, GL_DEPTH_ATTACHMENT);
        checkTarget();
        resolved = makeTarget(w, h, GL_RGBA8, GL_UNSIGNED_BYTE);
        view = makeTarget(w, h, GL_RGBA8, GL_UNSIGNED_BYTE);
        // Down to a few pixels, so the glow is equally wide at every resolution.
        // 10 bits per colour, or the soft edges would show steps.
        while (glow.size() < 2 || h >> glow.size() > 24) {
            const int k = int(glow.size()) + 1;
            glow.push_back(makeTarget(std::max(w >> k, 1), std::max(h >> k, 1), GL_RGB10_A2, GL_UNSIGNED_INT_2_10_10_10_REV));
        }
    }

    /// Fills `to` by running a shader once for every pixel.
    void fullScreen(const Target& to, GLuint source) {
        glBindFramebuffer(GL_FRAMEBUFFER, to.fbo);
        glViewport(0, 0, to.width, to.height);
        glBindTexture(GL_TEXTURE_2D, source);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++stats.drawCalls;
    }

    /// Blurs what shines: half the size again and again, then back up, adding
    /// every size to the next. Small sizes give the wide, soft part.
    void blurGlow() {
        glBindVertexArray(emptyVao);
        down.use();
        glUniform1i(down["uSource"], 0);
        for (size_t i = 0; i < glow.size(); ++i) {
            glUniform1i(down["uFirst"], i == 0);
            fullScreen(glow[i], i == 0 ? resolved.texture : glow[i - 1].texture);
        }
        up.use();
        glUniform1i(up["uSource"], 0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (size_t i = glow.size() - 1; i > 0; --i) fullScreen(glow[i - 1], glow[i].texture);
        glDisable(GL_BLEND);
    }

    void drawParticles(const Mat4& viewProj, Vec3 right, Vec3 upwards) {
        if (dust.empty() && sparks.empty()) return;
        // See-through things have to be drawn from far to near.
        const Vec3 eye = camera.position;
        for (auto* list : {&dust, &sparks})
            std::sort(list->begin(), list->end(), [&](const ParticleVertex& a, const ParticleVertex& b) {
                return length(a.position - eye) > length(b.position - eye);
            });
        particles.use();
        glUniformMatrix4fv(particles["uViewProj"], 1, GL_FALSE, viewProj.m);
        glUniform3f(particles["uRight"], right.x, right.y, right.z);
        glUniform3f(particles["uUp"], upwards.x, upwards.y, upwards.z);
        glBindVertexArray(particleVao);
        glBindBuffer(GL_ARRAY_BUFFER, particleBuffer);
        const size_t first = dust.size();
        dust.insert(dust.end(), sparks.begin(), sparks.end());
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(dust.size() * sizeof(ParticleVertex)), dust.data(), GL_STREAM_DRAW);
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        auto run = [&](size_t from, size_t to) {
            if (from == to) return;
            const size_t start = from * sizeof(ParticleVertex);
            attribute(0, 4, sizeof(ParticleVertex), start, true);
            attribute(1, 4, sizeof(ParticleVertex), start + offsetof(ParticleVertex, color), true);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(to - from));
            ++stats.drawCalls;
        };
        // Both cover what is behind them. Dust also hides its glow, sparks have their own.
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
        run(0, first);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        run(first, dust.size());
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    void drawMeshes() {
        for (GpuMesh& m : meshes) {
            if (m.queue.empty()) continue;
            glBindVertexArray(m.vao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, m.count, GLsizei(m.queue.size()));
            ++stats.drawCalls;
        }
    }

    /// One call for each run of the same texture. Queues are sorted by it.
    void drawTextured() {
        for (GpuMesh& m : meshes) {
            if (m.queue.empty()) continue;  // also those that were destroyed
            glBindVertexArray(m.vao);
            glBindBuffer(GL_ARRAY_BUFFER, m.instances);
            for (size_t first = 0, last; first < m.queue.size(); first = last) {
                const TextureHandle texture = m.queue[first].texture;
                for (last = first; last < m.queue.size() && m.queue[last].texture == texture;) ++last;
                glBindTexture(GL_TEXTURE_2D, textures[texture]);
                instanceAttributes(first);
                glDrawArraysInstanced(GL_TRIANGLES, 0, m.count, GLsizei(last - first));
                ++stats.drawCalls;
            }
            instanceAttributes(0);
        }
    }

    /// Points the bound vertex array at the instances from `first` on.
    static void instanceAttributes(size_t first) {
        const size_t start = first * sizeof(Instance);
        for (GLuint i = 0; i < 4; ++i) attribute(2 + i, 4, sizeof(Instance), start + i * 16, true);  // the matrix
        attribute(6, 4, sizeof(Instance), start + offsetof(Instance, color), true);
        attribute(7, 3, sizeof(Instance), start + offsetof(Instance, roughness), true);
    }
};

Renderer::Renderer(std::string shaderDir) {
    loadGl();
    impl_ = std::make_unique<Impl>(shaderDir);
}
Renderer::~Renderer() = default;

MeshHandle Renderer::createMesh(const MeshData& data) {
    GpuMesh m;
    m.count = GLsizei(data.vertices.size());
    glGenVertexArrays(1, &m.vao);
    glBindVertexArray(m.vao);
    glGenBuffers(1, &m.vertices);
    glBindBuffer(GL_ARRAY_BUFFER, m.vertices);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.vertices.size() * sizeof(Vertex)), data.vertices.data(),
                 GL_STATIC_DRAW);
    attribute(0, 3, sizeof(Vertex), 0);
    attribute(1, 3, sizeof(Vertex), offsetof(Vertex, normal));
    attribute(8, 2, sizeof(Vertex), offsetof(Vertex, u));
    glGenBuffers(1, &m.instances);
    glBindBuffer(GL_ARRAY_BUFFER, m.instances);
    Impl::instanceAttributes(0);
    if (!impl_->freeMeshes.empty()) {
        MeshHandle slot = impl_->freeMeshes.back();
        impl_->freeMeshes.pop_back();
        impl_->meshes[slot] = std::move(m);
        return slot;
    }
    impl_->meshes.push_back(std::move(m));
    return MeshHandle(impl_->meshes.size() - 1);
}

void Renderer::destroyMesh(MeshHandle mesh) {
    Impl::free(impl_->meshes.at(mesh));
    impl_->freeMeshes.push_back(mesh);
}

TextureHandle Renderer::createTexture(int width, int height, const unsigned char* pixels) {
    GLuint id = Impl::upload(width, height, pixels);
    if (!impl_->freeTextures.empty()) {
        TextureHandle slot = impl_->freeTextures.back();
        impl_->freeTextures.pop_back();
        impl_->textures[slot] = id;
        return slot;
    }
    impl_->textures.push_back(id);
    return TextureHandle(impl_->textures.size() - 1);
}

void Renderer::destroyTexture(TextureHandle texture) {
    glDeleteTextures(1, &impl_->textures.at(texture));
    impl_->textures[texture] = 0;
    impl_->freeTextures.push_back(texture);
}

void Renderer::reloadChangedShaders() {
    for (Program* p : {&impl_->scene, &impl_->shadow, &impl_->sky, &impl_->ui, &impl_->lines, &impl_->particles, &impl_->down,
                       &impl_->up, &impl_->post}) p->reloadIfChanged();
}

void Renderer::beginFrame(int width, int height, const Camera& camera, bool toViewport) {
    impl_->width = std::max(width, 1);
    impl_->height = std::max(height, 1);
    impl_->toViewport = toViewport;
    impl_->camera = camera;
    impl_->lights.clear();
    impl_->uiVertices.clear();
    impl_->lineVertices.clear();
    impl_->dust.clear();
    impl_->sparks.clear();
    impl_->stats = {};
}

void Renderer::draw(MeshHandle mesh, const Mat4& model, const Material& m) {
    impl_->meshes.at(mesh).queue.push_back({model, m.color, m.emissive, m.roughness, m.grid, m.tile, m.texture});
    ++impl_->stats.instances;
}

void Renderer::light(Vec3 position, const PointLight& light) { impl_->lights.push_back({position, light}); }

void Renderer::line(Vec3 a, Vec3 b, Vec3 c, float alpha) {
    for (Vec3 p : {a, b}) impl_->lineVertices.push_back({p, c.x, c.y, c.z, alpha});
}

void Renderer::boxLines(Vec3 center, Vec3 size, Vec3 color, float alpha, Quat rotation) {
    auto corner = [&](int i) {
        return center + rotate(rotation, {size.x * (i & 1 ? 0.5f : -0.5f), size.y * (i & 2 ? 0.5f : -0.5f),
                                          size.z * (i & 4 ? 0.5f : -0.5f)});
    };
    for (int i = 0; i < 8; ++i)
        for (int bit : {1, 2, 4})
            if (!(i & bit)) line(corner(i), corner(i | bit), color, alpha);
}

void Renderer::particle(Vec3 position, float radius, Vec3 color, float alpha, bool glow) {
    (glow ? impl_->sparks : impl_->dust).push_back({position, radius, color, alpha});
    ++impl_->stats.instances;
}

unsigned Renderer::viewportTexture() const { return impl_->view.texture; }

std::vector<unsigned char> Renderer::viewportPixels() const {
    const Impl::Target& view = impl_->view;
    const size_t row = size_t(view.width) * 4, height = size_t(view.height);
    std::vector<unsigned char> raw(row * height), out(row * height);
    glBindFramebuffer(GL_FRAMEBUFFER, view.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, view.width, view.height, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (size_t y = 0; y < height; ++y) std::copy_n(&raw[(height - 1 - y) * row], row, &out[y * row]);
    return out;
}

unsigned Renderer::createImage(int width, int height, const unsigned char* pixels) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}

void Renderer::destroyImage(unsigned id) { glDeleteTextures(1, &id); }

void Renderer::clearWindow(int width, int height, Vec3 c) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(c.x, c.y, c.z, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Renderer::rect(float x, float y, float w, float h, Vec3 c, float alpha) {
    UiVertex a{x, y, c.x, c.y, c.z, alpha}, b = a, d = a, e = a;
    b.x += w;
    d.x += w, d.y += h;
    e.y += h;
    for (const UiVertex& v : {a, b, d, a, d, e}) impl_->uiVertices.push_back(v);
}

void Renderer::text(float x, float y, float pixel, const std::string& s, Vec3 color) {
    for (char raw : s) {
        int c = std::toupper(static_cast<unsigned char>(raw));
        if (c < 32 || c > 90) c = '?';
        for (int col = 0; col < 5; ++col)
            for (int row = 0; row < 8; ++row)
                if (kFont[c - 32][col] >> row & 1) rect(x + col * pixel, y + row * pixel, pixel, pixel, color);
        x += 6 * pixel;
    }
}

void Renderer::endFrame() {
    Impl& r = *impl_;
    const Camera& cam = r.camera;
    float aspect = float(r.width) / float(std::max(r.height, 1));
    Mat4 viewProj = perspective(cam.fovY, aspect, 0.1f, 300.0f) * lookAt(cam.position, cam.target, {0, 1, 0});

    bool glowing = !r.sparks.empty();
    for (GpuMesh& m : r.meshes) {
        if (m.queue.empty()) continue;
        for (const Instance& i : m.queue) glowing |= i.emissive > 0;
        std::stable_sort(m.queue.begin(), m.queue.end(),
                         [](const Instance& a, const Instance& b) { return a.texture < b.texture; });
        glBindBuffer(GL_ARRAY_BUFFER, m.instances);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m.queue.size() * sizeof(Instance)), m.queue.data(), GL_STREAM_DRAW);
    }

    // The shadow box follows the camera target in whole texels, or edges shimmer.
    Mat4 toLight = lookAt({}, -kSun, {0, 1, 0});
    Vec3 centre = transformPoint(toLight, cam.target);
    float texel = 2 * kShadowRange / kShadowSize;
    Mat4 snap;
    snap.m[12] = -std::floor(centre.x / texel) * texel;
    snap.m[13] = -std::floor(centre.y / texel) * texel;
    snap.m[14] = -centre.z;
    Mat4 lightViewProj = orthographic(kShadowRange, kShadowRange, -60, 60) * snap * toLight;

    // 1: depth from the sun
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, r.shadowFbo);
    glViewport(0, 0, kShadowSize, kShadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    r.shadow.use();
    glUniformMatrix4fv(r.shadow["uLightViewProj"], 1, GL_FALSE, lightViewProj.m);
    r.drawMeshes();

    // 2: the lit scene
    r.resizeTargets(r.width, r.height);
    glBindFramebuffer(GL_FRAMEBUFFER, r.msFbo);
    glViewport(0, 0, r.width, r.height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Program& s = r.scene;
    s.use();
    glUniformMatrix4fv(s["uViewProj"], 1, GL_FALSE, viewProj.m);
    glUniformMatrix4fv(s["uLightViewProj"], 1, GL_FALSE, lightViewProj.m);
    glUniform3f(s["uCamera"], cam.position.x, cam.position.y, cam.position.z);
    glUniform3f(s["uSun"], kSun.x, kSun.y, kSun.z);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r.shadowMap);
    glUniform1i(s["uShadowMap"], 0);
    glActiveTexture(GL_TEXTURE1);
    glUniform1i(s["uTexture"], 1);
    // Only a few lights fit, so the ones nearest to the target win.
    std::sort(r.lights.begin(), r.lights.end(), [&](const QueuedLight& a, const QueuedLight& b) {
        return length(a.position - cam.target) < length(b.position - cam.target);
    });
    int lightCount = std::min(int(r.lights.size()), kMaxLights);
    float positions[kMaxLights * 4] = {}, colors[kMaxLights * 3] = {};
    for (int i = 0; i < lightCount; ++i) {
        const QueuedLight& l = r.lights[size_t(i)];
        for (int k = 0; k < 3; ++k) {
            positions[i * 4 + k] = l.position[k];
            colors[i * 3 + k] = l.light.color[k];
        }
        positions[i * 4 + 3] = l.light.radius;
    }
    glUniform1i(s["uLightCount"], lightCount);
    glUniform4fv(s["uLightPos"], kMaxLights, positions);
    glUniform3fv(s["uLightColor"], kMaxLights, colors);
    r.drawTextured();
    glActiveTexture(GL_TEXTURE0);

    // 3: sky, only where nothing was drawn
    Vec3 forward = normalize(cam.target - cam.position), right = normalize(cross(forward, {0, 1, 0}));
    Vec3 up = cross(right, forward);
    float tanY = std::tan(cam.fovY * 0.5f);
    const Vec3 sideways = right, upwards = up;
    right *= tanY * aspect;
    up *= tanY;
    r.sky.use();
    glUniform3f(r.sky["uForward"], forward.x, forward.y, forward.z);
    glUniform3f(r.sky["uRight"], right.x, right.y, right.z);
    glUniform3f(r.sky["uUp"], up.x, up.y, up.z);
    glUniform3f(r.sky["uSun"], kSun.x, kSun.y, kSun.z);
    glDepthMask(GL_FALSE);
    glBindVertexArray(r.emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthMask(GL_TRUE);
    ++r.stats.drawCalls;

    // 4: particles
    r.drawParticles(viewProj, sideways, upwards);

    // 5: editor lines
    if (!r.lineVertices.empty()) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        r.lines.use();
        glUniformMatrix4fv(r.lines["uViewProj"], 1, GL_FALSE, viewProj.m);
        glBindVertexArray(r.lineVao);
        glBindBuffer(GL_ARRAY_BUFFER, r.lineBuffer);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(r.lineVertices.size() * sizeof(LineVertex)), r.lineVertices.data(),
                     GL_STREAM_DRAW);
        glDrawArrays(GL_LINES, 0, GLsizei(r.lineVertices.size()));
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        ++r.stats.drawCalls;
    }

    // 6: the glow, and the finished picture
    glBindFramebuffer(GL_READ_FRAMEBUFFER, r.msFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, r.resolved.fbo);
    glBlitFramebuffer(0, 0, r.width, r.height, 0, 0, r.width, r.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    if (glowing) r.blurGlow();
    r.post.use();
    glUniform1i(r.post["uScene"], 0);
    glUniform1i(r.post["uGlow"], 1);
    glUniform1f(r.post["uStrength"], glowing ? kGlowStrength : 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, r.glow[0].texture);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(r.emptyVao);
    r.fullScreen({r.toViewport ? r.view.fbo : 0, 0, r.width, r.height}, r.resolved.texture);

    // 7: hud, which should stay crisp
    if (!r.uiVertices.empty()) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        r.ui.use();
        glUniform2f(r.ui["uScreen"], float(r.width), float(r.height));
        glBindVertexArray(r.uiVao);
        glBindBuffer(GL_ARRAY_BUFFER, r.uiBuffer);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(r.uiVertices.size() * sizeof(UiVertex)), r.uiVertices.data(),
                     GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(r.uiVertices.size()));
        glDisable(GL_BLEND);
        ++r.stats.drawCalls;
    }
    for (GpuMesh& m : r.meshes) m.queue.clear();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

FrameStats Renderer::stats() const { return impl_->stats; }

std::vector<unsigned char> Renderer::readPixels(int width, int height) {
    std::vector<unsigned char> pixels(size_t(width) * size_t(height) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
}

}  // namespace kiln
