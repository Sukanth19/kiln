#pragma once
#include "vec_math.h"
#include <cstdint>

namespace kiln {

using MeshHandle = uint32_t;
using TextureHandle = uint32_t;  // 0 is plain white

struct Transform {
    Vec3 position;
    Quat rotation;
    Vec3 scale{1, 1, 1};
    // State at the previous fixed tick; rendering blends between the two.
    Vec3 prevPosition;
    Quat prevRotation;

    static Transform at(Vec3 p, Vec3 s = {1, 1, 1}) { return {p, {}, s, p, {}}; }
    /// Moves without leaving an interpolated streak.
    void teleport(Vec3 p) { position = prevPosition = p; }
};

struct Material {
    Vec3 color{0.8f, 0.8f, 0.8f};
    float roughness = 0.7f;
    float emissive = 0.0f;
    float grid = 0.0f;  // strength of the world space grid lines
    float tile = 0.0f;  // units per repeat on every side of a box, 0: use the mesh's own uvs
    TextureHandle texture = 0;
};

struct MeshRenderer {
    MeshHandle mesh = 0;
    Material material;
};

struct PointLight {
    Vec3 color{1, 1, 1};
    float radius = 6.0f;
};

/// Centred on the transform and turned with it, but not scaled by it.
struct Collider {
    enum class Shape { Sphere, Box } shape = Shape::Box;
    Vec3 half{0.5f, 0.5f, 0.5f};  // box half extents
    float radius = 0.5f;          // sphere radius
    bool trigger = false;         // reports contacts but does not push

    static Collider box(Vec3 size, bool isTrigger = false) { return {Shape::Box, size * 0.5f, 0, isTrigger}; }
    static Collider sphere(float r, bool isTrigger = false) { return {Shape::Sphere, {r, r, r}, r, isTrigger}; }
};

/// A collider without a RigidBody is static. inverseMass 0 is kinematic: it
/// moves with its velocity and nothing can push it.
struct RigidBody {
    Vec3 velocity;
    Vec3 angularVelocity;
    float inverseMass = 1.0f;
    float friction = 0.6f;
    float restitution = 0.0f;
    bool upright = false;  // collisions never turn it
};

}  // namespace kiln
