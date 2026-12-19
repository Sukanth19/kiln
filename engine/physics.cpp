#include "physics.h"

namespace kiln {
namespace {

constexpr float kSlop = 0.005f;       // overlap that is left alone, keeps contacts alive
constexpr float kCorrection = 0.3f;   // share of the remaining overlap fixed per step
constexpr float kBounceSpeed = 1.0f;  // slower impacts do not bounce
constexpr float kMargin = 0.02f;      // corners this close to a touching face count too

bool sphereSphere(Vec3 pa, float ra, Vec3 pb, float rb, Manifold& out) {
    Vec3 d = pb - pa;
    float dist = length(d);
    if (dist >= ra + rb) return false;
    out.normal = dist > 1e-6f ? d * (1 / dist) : Vec3{0, 1, 0};
    out.points[0] = {pa + out.normal * ra, ra + rb - dist};
    out.count = 1;
    return true;
}

// The normal points from the box to the sphere.
bool boxSphere(const Transform& box, Vec3 half, Vec3 sphere, float radius, Manifold& out) {
    Vec3 local = rotate(conjugate(box.rotation), sphere - box.position), closest, normal;
    for (int i = 0; i < 3; ++i) closest[i] = std::clamp(local[i], -half[i], half[i]);
    Vec3 d = local - closest;
    float dist = length(d), depth;
    if (dist >= radius) return false;
    if (dist > 1e-6f) {
        normal = d * (1 / dist);
        depth = radius - dist;
    } else {
        // The centre is inside the box: leave through the nearest face.
        int axis = 0;
        float best = 1e30f;
        for (int i = 0; i < 3; ++i) {
            float gap = half[i] - std::fabs(local[i]);
            if (gap < best) { best = gap; axis = i; }
        }
        normal[axis] = local[axis] < 0 ? -1.0f : 1.0f;
        depth = best + radius;
    }
    out.normal = rotate(box.rotation, normal);
    out.points[0] = {sphere - out.normal * radius, depth};
    out.count = 1;
    return true;
}

struct Box {
    Vec3 center, half, axes[3];
    Box(const Transform& t, Vec3 h) : center(t.position), half(h) {
        for (int i = 0; i < 3; ++i) {
            Vec3 unit;
            unit[i] = 1;
            axes[i] = rotate(t.rotation, unit);
        }
    }
    float reach(Vec3 direction) const {
        float sum = 0;
        for (int i = 0; i < 3; ++i) sum += half[i] * std::fabs(dot(axes[i], direction));
        return sum;
    }
};

/// The touching area of a face of `ref` and whatever `other` turns towards it.
/// `normal` points out of that face.
void facePoints(const Box& ref, const Box& other, int axis, Vec3 normal, Manifold& out) {
    // The face of the other box that looks back at us the most.
    int facing = 0;
    float most = -1;
    for (int i = 0; i < 3; ++i)
        if (float d = std::fabs(dot(other.axes[i], normal)); d > most) most = d, facing = i;
    const int u = (facing + 1) % 3, v = (facing + 2) % 3;
    const Vec3 side = other.axes[facing] * (dot(other.axes[facing], normal) > 0 ? -other.half[facing] : other.half[facing]);
    const Vec3 du = other.axes[u] * other.half[u], dv = other.axes[v] * other.half[v];
    const Vec3 middle = other.center + side;
    Vec3 polygon[12] = {middle + du + dv, middle - du + dv, middle - du - dv, middle + du - dv}, next[12];
    int count = 4;

    // Cut it off at the four sides of our face. Each cut adds one corner at most.
    for (int k = 1; k <= 2; ++k)
        for (float sign : {1.0f, -1.0f}) {
            const int edge = (axis + k) % 3;
            const Vec3 plane = ref.axes[edge] * sign;
            auto outside = [&](Vec3 p) { return dot(p - ref.center, plane) - ref.half[edge]; };
            int kept = 0;
            for (int i = 0; i < count; ++i) {
                Vec3 a = polygon[i], b = polygon[(i + 1) % count];
                float da = outside(a), db = outside(b);
                if (da <= 0) next[kept++] = a;
                if ((da < 0 && db > 0) || (da > 0 && db < 0)) next[kept++] = lerp(a, b, da / (da - db));
            }
            std::copy(next, next + kept, polygon);
            count = kept;
        }

    Manifold::Point found[12];
    int n = 0;
    for (int i = 0; i < count; ++i) {
        float depth = ref.half[axis] - dot(polygon[i] - ref.center, normal);
        if (depth > -kMargin) found[n++] = {polygon[i] + normal * (depth * 0.5f), depth};
    }
    if (n <= 4) {
        std::copy(found, found + n, out.points);
        out.count = n;
        return;
    }
    // Four are enough if they are far apart: the deepest, the one farthest from
    // it, and the widest to both sides of the line between them.
    auto take = [&](auto&& score) {
        int best = 0;
        for (int i = 1; i < n; ++i)
            if (score(found[i]) > score(found[best])) best = i;
        out.points[out.count++] = found[best];
        found[best] = found[--n];
    };
    take([](const Manifold::Point& p) { return p.depth; });
    const Vec3 first = out.points[0].position;
    take([&](const Manifold::Point& p) { return dot(p.position - first, p.position - first); });
    const Vec3 across = cross(out.points[1].position - first, normal);
    take([&](const Manifold::Point& p) { return dot(p.position - first, across); });
    take([&](const Manifold::Point& p) { return -dot(p.position - first, across); });
}

/// Separating axis test: boxes only overlap if their shadows overlap on every
/// face normal and on every cross product of two edges.
bool boxBox(const Box& a, const Box& b, Manifold& out) {
    const Vec3 d = b.center - a.center;
    float best = 1e30f;
    int bestAxis = -1;  // 0-2 faces of a, 3-5 faces of b, then pairs of edges
    Vec3 normal;
    auto test = [&](Vec3 axis, int index, float bias) {
        const float distance = dot(d, axis), overlap = a.reach(axis) + b.reach(axis) - std::fabs(distance);
        if (overlap <= 0) return false;
        // Faces give steadier contacts, so anything later has to be clearly better.
        if (overlap + bias < best) {
            best = overlap;
            bestAxis = index;
            normal = distance < 0 ? -axis : axis;
        }
        return true;
    };
    for (int i = 0; i < 3; ++i)
        if (!test(a.axes[i], i, 0)) return false;
    for (int i = 0; i < 3; ++i)
        if (!test(b.axes[i], 3 + i, 0.002f)) return false;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            Vec3 axis = cross(a.axes[i], b.axes[j]);
            float l = length(axis);
            if (l > 1e-3f && !test(axis * (1 / l), 6 + i * 3 + j, 0.005f)) return false;
        }

    out.normal = normal;
    if (bestAxis < 3) {
        facePoints(a, b, bestAxis, normal, out);
    } else if (bestAxis < 6) {
        facePoints(b, a, bestAxis - 3, -normal, out);
    } else {
        // Two edges cross: the middle of the shortest line between them.
        const int i = (bestAxis - 6) / 3, j = (bestAxis - 6) % 3;
        Vec3 pa = a.center, pb = b.center;
        for (int k = 0; k < 3; ++k) {
            if (k != i) pa += a.axes[k] * (dot(a.axes[k], normal) > 0 ? a.half[k] : -a.half[k]);
            if (k != j) pb -= b.axes[k] * (dot(b.axes[k], normal) > 0 ? b.half[k] : -b.half[k]);
        }
        const Vec3 u = a.axes[i], v = b.axes[j], w = pa - pb;
        const float uv = dot(u, v), down = 1 - uv * uv;
        const float s = (uv * dot(v, w) - dot(u, w)) / down, t = (dot(v, w) - uv * dot(u, w)) / down;
        out.points[0] = {(pa + u * s + pb + v * t) * 0.5f, best};
        out.count = 1;
    }
    return out.count > 0;
}

}  // namespace

bool Physics::collide(const Transform& a, const Collider& ca, const Transform& b, const Collider& cb, Manifold& out) {
    using Shape = Collider::Shape;
    out.count = 0;
    if (ca.shape == Shape::Sphere && cb.shape == Shape::Sphere)
        return sphereSphere(a.position, ca.radius, b.position, cb.radius, out);
    if (ca.shape == Shape::Box && cb.shape == Shape::Box) return boxBox(Box(a, ca.half), Box(b, cb.half), out);
    if (ca.shape == Shape::Box) return boxSphere(a, ca.half, b.position, cb.radius, out);
    bool hit = boxSphere(b, cb.half, a.position, ca.radius, out);
    out.normal = -out.normal;
    return hit;
}

Vec3 Physics::Body::spin(Vec3 torque) const {
    Vec3 out;
    for (int i = 0; i < 3; ++i) out += axes[i] * (dot(axes[i], torque) * invInertia[i]);
    return out;
}

void Physics::addConstraint(Body& a, Body& b, const Manifold& m, float dt, float& speed) {
    Constraint c{};
    c.a = &a;
    c.b = &b;
    c.directions[0] = m.normal;
    c.directions[1] = normalize(cross(m.normal, std::fabs(m.normal.y) < 0.7f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
    c.directions[2] = cross(m.normal, c.directions[1]);
    const float fa = a.rigid ? a.rigid->friction : 1, fb = b.rigid ? b.rigid->friction : 1;
    const float restitution = std::max(a.rigid ? a.rigid->restitution : 0, b.rigid ? b.rigid->restitution : 0);
    c.friction = std::sqrt(fa * fb);
    c.count = m.count;
    for (int i = 0; i < m.count; ++i) {
        Point& p = c.points[i];
        p.armA = m.points[i].position - a.transform->position;
        p.armB = m.points[i].position - b.transform->position;
        p.depth = m.points[i].depth;
        for (int k = 0; k < 3; ++k) {
            p.leverA[k] = cross(p.armA, c.directions[k]);
            p.leverB[k] = cross(p.armB, c.directions[k]);
            p.spinA[k] = a.spin(p.leverA[k]);
            p.spinB[k] = b.spin(p.leverB[k]);
            p.mass[k] = 1 / (a.invMass + b.invMass + dot(p.leverA[k], p.spinA[k]) + dot(p.leverB[k], p.spinB[k]));
        }
        const float approach = -speedAlong(c, p, 0);
        speed = std::max(speed, approach);
        // A point that does not touch yet may still close its gap.
        p.bounce = p.depth < 0 ? p.depth / dt : approach > kBounceSpeed ? approach * restitution : 0;
    }
    constraints_.push_back(c);
}

float Physics::speedAlong(const Constraint& c, const Point& p, int k) {
    float v = 0;
    if (const RigidBody* b = c.b->rigid) v += dot(b->velocity, c.directions[k]) + dot(b->angularVelocity, p.leverB[k]);
    if (const RigidBody* a = c.a->rigid) v -= dot(a->velocity, c.directions[k]) + dot(a->angularVelocity, p.leverA[k]);
    return v;
}

void Physics::apply(Constraint& c, const Point& p, int k, float impulse) {
    if (RigidBody* b = c.b->rigid) {
        b->velocity += c.directions[k] * (impulse * c.b->invMass);
        b->angularVelocity += p.spinB[k] * impulse;
    }
    if (RigidBody* a = c.a->rigid) {
        a->velocity -= c.directions[k] * (impulse * c.a->invMass);
        a->angularVelocity -= p.spinA[k] * impulse;
    }
}

void Physics::reuseImpulses(Constraint& c) const {
    auto before = [](const Memory& m, const Constraint& k) {
        return m.a.index != k.a->entity.index ? m.a.index < k.a->entity.index : m.b.index < k.b->entity.index;
    };
    const auto begin = std::lower_bound(memory_.begin(), memory_.end(), c, before);
    bool used[4] = {};
    for (int i = 0; i < c.count; ++i) {
        Point& p = c.points[i];
        // The same point as before if it stayed in place on one of the bodies.
        float nearest = 0.1f;
        int match = -1;
        for (auto m = begin; m != memory_.end() && m->a == c.a->entity && m->b == c.b->entity; ++m) {
            const int k = int(m - begin);
            const float off = std::min(length(m->armA - p.armA), length(m->armB - p.armB));
            if (!used[k] && off < nearest) nearest = off, match = k;
        }
        if (match < 0) continue;
        used[match] = true;
        const Memory& m = *(begin + match);
        p.impulse[0] = m.normalImpulse;
        for (int k = 1; k < 3; ++k) p.impulse[k] = dot(m.frictionImpulse, c.directions[k]);
        for (int k = 0; k < 3; ++k) apply(c, p, k, p.impulse[k]);
    }
}

void Physics::solve(Constraint& c) {
    for (int i = 0; i < c.count; ++i) {
        Point& p = c.points[i];
        // Clamp the running total, not the step, so iterations can take impulse back.
        const float total = std::max(p.impulse[0] + (p.bounce - speedAlong(c, p, 0)) * p.mass[0], 0.0f);
        apply(c, p, 0, total - p.impulse[0]);
        p.impulse[0] = total;

        // Coulomb friction, limited by how hard the surfaces are pressed together.
        float u = p.impulse[1] - speedAlong(c, p, 1) * p.mass[1], v = p.impulse[2] - speedAlong(c, p, 2) * p.mass[2];
        const float limit = c.friction * total, size = std::sqrt(u * u + v * v);
        if (size > limit) u *= limit / size, v *= limit / size;
        apply(c, p, 1, u - p.impulse[1]);
        apply(c, p, 2, v - p.impulse[2]);
        p.impulse[1] = u;
        p.impulse[2] = v;
    }
}

void Physics::separate(Constraint& c) {
    Body &a = *c.a, &b = *c.b;
    const Vec3 normal = c.directions[0];
    for (int i = 0; i < c.count; ++i) {
        Point& p = c.points[i];
        const float wanted = std::max(p.depth - kSlop, 0.0f) * kCorrection;
        const float moved = dot(b.push - a.push, normal) + dot(b.turn, p.leverB[0]) - dot(a.turn, p.leverA[0]);
        const float total = std::max(p.pushImpulse + (wanted - moved) * p.mass[0], 0.0f);
        const float impulse = total - p.pushImpulse;
        if (impulse == 0) continue;
        p.pushImpulse = total;
        b.push += normal * (impulse * b.invMass);
        b.turn += p.spinB[0] * impulse;
        a.push -= normal * (impulse * a.invMass);
        a.turn -= p.spinA[0] * impulse;
    }
}

void Physics::step(Registry& registry, float dt) {
    bodies_.clear();
    contacts_.clear();
    constraints_.clear();

    registry.each<Transform, Collider>([&](Entity e, Transform& t, Collider& c) {
        RigidBody* r = registry.tryGet<RigidBody>(e);
        Body b{};
        b.entity = e;
        b.transform = &t;
        b.collider = &c;
        b.rigid = r;
        b.invMass = r ? r->inverseMass : 0;
        if (r && b.invMass > 0) r->velocity += gravity * dt;
        const Box box(t, c.half);
        std::copy(box.axes, box.axes + 3, b.axes);
        Vec3 reach{c.radius, c.radius, c.radius};
        if (c.shape == Collider::Shape::Box) reach = {box.reach({1, 0, 0}), box.reach({0, 1, 0}), box.reach({0, 0, 1})};
        b.min = t.position - reach;
        b.max = t.position + reach;
        if (b.invMass > 0 && !r->upright)
            for (int i = 0; i < 3; ++i) {
                const float u = c.half[(i + 1) % 3], v = c.half[(i + 2) % 3];
                const float size = c.shape == Collider::Shape::Sphere ? 0.4f * c.radius * c.radius : (u * u + v * v) / 3;
                b.invInertia[i] = size > 0 ? b.invMass / size : 0;
            }
        bodies_.push_back(b);
    });

    // Sweep and prune: sorted by min x, a body only overlaps its neighbours.
    std::sort(bodies_.begin(), bodies_.end(), [](const Body& a, const Body& b) {
        return a.min.x != b.min.x ? a.min.x < b.min.x : a.entity.index < b.entity.index;
    });
    for (size_t i = 0; i < bodies_.size(); ++i)
        for (size_t j = i + 1; j < bodies_.size() && bodies_[j].min.x < bodies_[i].max.x; ++j) {
            // The order within a pair stays the same from step to step.
            const bool swap = bodies_[j].entity.index < bodies_[i].entity.index;
            Body &a = bodies_[swap ? j : i], &b = bodies_[swap ? i : j];
            if (a.invMass + b.invMass == 0) continue;
            if (a.min.y >= b.max.y || b.min.y >= a.max.y || a.min.z >= b.max.z || b.min.z >= a.max.z) continue;
            Manifold m;
            if (!collide(*a.transform, *a.collider, *b.transform, *b.collider, m)) continue;
            Contact hit{a.entity, b.entity, m.normal, 0, a.collider->trigger || b.collider->trigger, 0,
                        m.points[0].position};
            for (int k = 0; k < m.count; ++k)
                if (m.points[k].depth > hit.depth) hit.depth = m.points[k].depth, hit.position = m.points[k].position;
            if (hit.trigger) {
                Vec3 v = (b.rigid ? b.rigid->velocity : Vec3{}) - (a.rigid ? a.rigid->velocity : Vec3{});
                hit.speed = std::max(-dot(v, m.normal), 0.0f);
            } else {
                addConstraint(a, b, m, dt, hit.speed);
            }
            contacts_.push_back(hit);
        }

    for (Constraint& c : constraints_) reuseImpulses(c);
    for (int i = 0; i < iterations; ++i) {
        for (Constraint& c : constraints_) solve(c);
        for (Constraint& c : constraints_) separate(c);
    }

    memory_.clear();
    for (const Constraint& c : constraints_)
        for (int i = 0; i < c.count; ++i) {
            const Point& p = c.points[i];
            memory_.push_back({c.a->entity, c.b->entity, p.armA, p.armB,
                               c.directions[1] * p.impulse[1] + c.directions[2] * p.impulse[2], p.impulse[0]});
        }
    std::stable_sort(memory_.begin(), memory_.end(), [](const Memory& x, const Memory& y) {
        return x.a.index != y.a.index ? x.a.index < y.a.index : x.b.index < y.b.index;
    });

    for (Body& b : bodies_) {
        if (!b.rigid) continue;
        b.transform->position += b.rigid->velocity * dt + b.push;
        const Vec3 turn = b.rigid->angularVelocity * dt + b.turn;
        if (float angle = length(turn); angle > 1e-7f)
            b.transform->rotation = normalize(Quat::axisAngle(turn, angle) * b.transform->rotation);
    }
}

}  // namespace kiln
