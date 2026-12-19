#pragma once
#include <algorithm>
#include <cmath>

namespace kiln {

constexpr float kPi = 3.14159265358979f;
inline float radians(float deg) { return deg * kPi / 180.0f; }

struct Vec3 {
    float x = 0, y = 0, z = 0;
    bool operator==(const Vec3&) const = default;
    float& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
    float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
    Vec3& operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(Vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return a += b; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return a -= b; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(Vec3 a, float s) { return a *= s; }
inline Vec3 operator*(float s, Vec3 a) { return a *= s; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
/// Returns the zero vector for a zero-length input.
inline Vec3 normalize(Vec3 a) {
    float l = length(a);
    return l > 1e-8f ? a * (1.0f / l) : Vec3{};
}
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline Vec3 horizontal(Vec3 a) { return {a.x, 0, a.z}; }

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
    static Quat axisAngle(Vec3 axis, float angle) {
        Vec3 v = normalize(axis) * std::sin(angle * 0.5f);
        return {v.x, v.y, v.z, std::cos(angle * 0.5f)};
    }
};
inline Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat normalize(Quat q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}
/// Normalized lerp along the shorter arc.
inline Quat nlerp(Quat a, Quat b, float t) {
    float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -1.0f : 1.0f;
    return normalize(Quat{a.x + (b.x * s - a.x) * t, a.y + (b.y * s - a.y) * t,
                          a.z + (b.z * s - a.z) * t, a.w + (b.w * s - a.w) * t});
}

inline Quat conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Vec3 rotate(Quat q, Vec3 v) {
    Vec3 u{q.x, q.y, q.z}, t = cross(u, v) * 2;
    return v + t * q.w + cross(u, t);
}
/// Degrees around x, y and z. Applied in the order z, x, y, so y is the heading.
inline Quat fromDegrees(Vec3 d) {
    return Quat::axisAngle({0, 1, 0}, radians(d.y)) * Quat::axisAngle({1, 0, 0}, radians(d.x)) *
           Quat::axisAngle({0, 0, 1}, radians(d.z));
}
inline Vec3 toDegrees(Quat q) {
    const float k = 180 / kPi, sinX = 2 * (q.w * q.x - q.y * q.z);
    if (std::fabs(sinX) > 0.99999f)  // straight up or down: y and z turn the same way
        return {std::copysign(90.0f, sinX), 2 * std::atan2(q.y, q.w) * k, 0};
    return {std::asin(sinX) * k, std::atan2(2 * (q.x * q.z + q.w * q.y), 1 - 2 * (q.x * q.x + q.y * q.y)) * k,
            std::atan2(2 * (q.x * q.y + q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z)) * k};
}

/// Column-major, so it can be handed to opengl as is. m[column * 4 + row]
struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};
inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            float sum = 0;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = sum;
        }
    return r;
}
/// Transforms a point and does the perspective divide.
inline Vec3 transformPoint(const Mat4& a, Vec3 p) {
    auto row = [&](int r) { return a.m[r] * p.x + a.m[4 + r] * p.y + a.m[8 + r] * p.z + a.m[12 + r]; };
    float w = row(3);
    return {row(0) / w, row(1) / w, row(2) / w};
}
/// translate * rotate * scale
inline Mat4 compose(Vec3 t, Quat q, Vec3 s) {
    Mat4 r;
    r.m[0] = (1 - 2 * (q.y * q.y + q.z * q.z)) * s.x;
    r.m[1] = 2 * (q.x * q.y + q.w * q.z) * s.x;
    r.m[2] = 2 * (q.x * q.z - q.w * q.y) * s.x;
    r.m[4] = 2 * (q.x * q.y - q.w * q.z) * s.y;
    r.m[5] = (1 - 2 * (q.x * q.x + q.z * q.z)) * s.y;
    r.m[6] = 2 * (q.y * q.z + q.w * q.x) * s.y;
    r.m[8] = 2 * (q.x * q.z + q.w * q.y) * s.z;
    r.m[9] = 2 * (q.y * q.z - q.w * q.x) * s.z;
    r.m[10] = (1 - 2 * (q.x * q.x + q.y * q.y)) * s.z;
    r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
    return r;
}
/// Right handed, looks down -z, depth in [-1, 1] (opengl convention).
inline Mat4 perspective(float fovY, float aspect, float zNear, float zFar) {
    float f = 1.0f / std::tan(fovY * 0.5f);
    Mat4 r;
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (zFar + zNear) / (zNear - zFar);
    r.m[11] = -1;
    r.m[14] = 2 * zFar * zNear / (zNear - zFar);
    r.m[15] = 0;
    return r;
}
inline Mat4 orthographic(float halfW, float halfH, float zNear, float zFar) {
    Mat4 r;
    r.m[0] = 1 / halfW;
    r.m[5] = 1 / halfH;
    r.m[10] = -2 / (zFar - zNear);
    r.m[14] = -(zFar + zNear) / (zFar - zNear);
    return r;
}
inline Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
    Vec3 f = normalize(target - eye), s = normalize(cross(f, up)), u = cross(s, f);
    Mat4 r;
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -dot(s, eye); r.m[13] = -dot(u, eye); r.m[14] = dot(f, eye);
    return r;
}

}  // namespace kiln
