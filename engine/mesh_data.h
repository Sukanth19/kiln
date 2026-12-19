#pragma once
#include "vec_math.h"
#include <istream>
#include <vector>

namespace kiln {

struct Vertex {
    Vec3 position, normal;
    float u = 0, v = 0;  // v points down, like the rows of an image
};

/// Triangle list on the cpu. Not indexed: flat shaded meshes share nothing.
struct MeshData {
    std::vector<Vertex> vertices;
};

MeshData makeCube();    // 1 x 1 x 1
MeshData makeSphere();  // diameter 1

/// Wavefront obj: v, vt, vn and f with any polygon size. Faces without normals get
/// flat ones. Throws std::runtime_error naming the line that is wrong.
MeshData parseObj(std::istream& in);

}  // namespace kiln
