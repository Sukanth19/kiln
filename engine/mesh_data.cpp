#include "mesh_data.h"
#include <sstream>
#include <stdexcept>
#include <string>

namespace kiln {

namespace {
/// Every side shows the whole texture, upright on the four walls.
Vertex cubeVertex(Vec3 p, Vec3 n) {
    if (n.y != 0) return {p, n, p.x + 0.5f, p.z + 0.5f};
    float across = n.x != 0 ? -p.z * n.x : p.x * n.z;
    return {p, n, across + 0.5f, 0.5f - p.y};
}
}  // namespace

MeshData makeCube() {
    MeshData mesh;
    for (int axis = 0; axis < 3; ++axis)
        for (float side : {-1.0f, 1.0f}) {
            Vec3 n, u, v;
            n[axis] = side;
            u[(axis + 1) % 3] = 0.5f;
            v[(axis + 2) % 3] = 0.5f * side;  // flips the winding with the side
            Vec3 c = n * 0.5f;
            for (Vec3 p : {c - u - v, c + u - v, c + u + v, c - u - v, c + u + v, c - u + v})
                mesh.vertices.push_back(cubeVertex(p, n));
        }
    return mesh;
}

MeshData makeSphere() {
    constexpr int kRings = 24, kSegments = 48;
    auto point = [](int ring, int segment) {
        float theta = kPi * float(ring) / kRings, phi = 2 * kPi * float(segment) / kSegments;
        Vec3 n{std::sin(theta) * std::cos(phi), std::cos(theta), -std::sin(theta) * std::sin(phi)};
        return Vertex{n * 0.5f, n, 2 * float(segment) / kSegments, float(ring) / kRings};
    };
    MeshData mesh;
    for (int r = 0; r < kRings; ++r)
        for (int s = 0; s < kSegments; ++s) {
            Vertex a = point(r, s), b = point(r + 1, s), c = point(r + 1, s + 1), d = point(r, s + 1);
            for (const Vertex& v : {a, b, c, a, c, d}) mesh.vertices.push_back(v);
        }
    return mesh;
}

MeshData parseObj(std::istream& in) {
    std::vector<Vec3> positions, normals, uvs;
    MeshData mesh;
    std::string text;
    for (int line = 1; std::getline(in, text); ++line) {
        auto fail = [&](const std::string& what) {
            throw std::runtime_error("line " + std::to_string(line) + ": " + what);
        };
        std::istringstream words(text);
        std::string tag;
        words >> tag;
        if (tag == "v" || tag == "vn") {
            Vec3 p;
            if (!(words >> p.x >> p.y >> p.z)) fail("expected three numbers");
            (tag == "v" ? positions : normals).push_back(p);
        } else if (tag == "vt") {
            Vec3 p;
            if (!(words >> p.x >> p.y)) fail("expected two numbers");
            uvs.push_back(p);
        } else if (tag == "f") {
            // Indices start at 1; negative ones count back from the end.
            auto lookup = [&](const std::string& s, const std::vector<Vec3>& from) {
                long i = 0;
                try { i = std::stol(s); } catch (const std::exception&) { fail("bad index '" + s + "'"); }
                if (i < 0) i += long(from.size()) + 1;
                if (i < 1 || i > long(from.size())) fail("index " + s + " is out of range");
                return from[size_t(i - 1)];
            };
            std::vector<Vertex> corners;
            bool hasNormals = true;
            for (std::string corner; words >> corner;) {  // v, v/t, v//n or v/t/n
                size_t s1 = corner.find('/');
                size_t s2 = s1 == std::string::npos ? s1 : corner.find('/', s1 + 1);
                Vertex v{lookup(corner.substr(0, s1), positions), {}, 0, 0};
                if (s1 != std::string::npos && s1 + 1 < std::min(s2, corner.size())) {
                    Vec3 uv = lookup(corner.substr(s1 + 1, s2 - s1 - 1), uvs);
                    v.u = uv.x;
                    v.v = 1 - uv.y;  // obj counts from the bottom
                }
                if (s2 != std::string::npos) v.normal = lookup(corner.substr(s2 + 1), normals);
                else hasNormals = false;
                corners.push_back(v);
            }
            if (corners.size() < 3) fail("a face needs at least three corners");
            for (size_t i = 2; i < corners.size(); ++i) {
                Vertex tri[3] = {corners[0], corners[i - 1], corners[i]};
                Vec3 flat = normalize(cross(tri[1].position - tri[0].position, tri[2].position - tri[0].position));
                for (Vertex& v : tri) {
                    if (!hasNormals) v.normal = flat;
                    mesh.vertices.push_back(v);
                }
            }
        }
    }
    if (mesh.vertices.empty()) throw std::runtime_error("no faces in obj");
    return mesh;
}

}  // namespace kiln
