#include "physics.h"

namespace kiln {
namespace {

constexpr float kSlop = 0.005f;       // overlap that is left alone, keeps contacts alive
constexpr float kCorrection = 0.3f;   // share of the remaining overlap fixed per step
constexpr float kBounceSpeed = 1.0f;  // slower impacts do not bounce

bool sphereSphere(Vec3 pa, float ra, Vec3 pb, float rb, Contact& out) {
    Vec3 d = pb - pa;
    float dist = length(d);
    if (dist >= ra + rb) return false;
    out.normal = dist > 1e-6f ? d * (1 / dist) : Vec3{0, 1, 0};
    out.depth = ra + rb - dist;
    return true;
}

// The normal points from the box to the sphere.
bool boxSphere(Vec3 box, Vec3 half, Vec3 sphere, float radius, Contact& out) {
    Vec3 local = sphere - box, closest;
    for (int i = 0; i < 3; ++i) closest[i] = std::clamp(local[i], -half[i], half[i]);
    Vec3 d = local - closest;
    float dist = length(d);
    if (dist >= radius) return false;
    if (dist > 1e-6f) {
        out.normal = d * (1 / dist);
        out.depth = radius - dist;
        return true;
    }
    // The centre is inside the box: leave through the nearest face.
    int axis = 0;
    float best = 1e30f;
    for (int i = 0; i < 3; ++i) {
        float gap = half[i] - std::fabs(local[i]);
        if (gap < best) { best = gap; axis = i; }
    }
    out.normal = {};
    out.normal[axis] = local[axis] < 0 ? -1.0f : 1.0f;
    out.depth = best + radius;
    return true;
}

bool boxBox(Vec3 pa, Vec3 ha, Vec3 pb, Vec3 hb, Contact& out) {
    Vec3 d = pb - pa;
    int axis = 0;
    float best = 1e30f;
    for (int i = 0; i < 3; ++i) {
        float overlap = ha[i] + hb[i] - std::fabs(d[i]);
        if (overlap <= 0) return false;
        if (overlap < best) { best = overlap; axis = i; }
    }
    out.normal = {};
    out.normal[axis] = d[axis] < 0 ? -1.0f : 1.0f;
    out.depth = best;
    return true;
}

}  // namespace

bool Physics::collide(const Body& a, const Body& b, Contact& out) {
    using Shape = Collider::Shape;
    Vec3 pa = a.transform->position, pb = b.transform->position;
    const Collider &ca = *a.collider, &cb = *b.collider;
    if (ca.shape == Shape::Sphere && cb.shape == Shape::Sphere)
        return sphereSphere(pa, ca.radius, pb, cb.radius, out);
    if (ca.shape == Shape::Box && cb.shape == Shape::Box) return boxBox(pa, ca.half, pb, cb.half, out);
    if (ca.shape == Shape::Box) return boxSphere(pa, ca.half, pb, cb.radius, out);
    bool hit = boxSphere(pb, cb.half, pa, ca.radius, out);
    out.normal = -out.normal;
    return hit;
}

void Physics::solve(Constraint& c) {
    // Only spheres have inertia, and their contact arm is along the normal.
    Vec3 armA = c.normal * c.a->collider->radius, armB = c.normal * -c.b->collider->radius;
    auto relativeVelocity = [&] {
        Vec3 v;
        if (c.b->rigid) v += c.b->rigid->velocity + cross(c.b->rigid->angularVelocity, armB);
        if (c.a->rigid) v -= c.a->rigid->velocity + cross(c.a->rigid->angularVelocity, armA);
        return v;
    };
    auto apply = [&](Vec3 p) {
        if (c.b->rigid) {
            c.b->rigid->velocity += p * c.b->invMass;
            c.b->rigid->angularVelocity += cross(armB, p) * c.b->invInertia;
        }
        if (c.a->rigid) {
            c.a->rigid->velocity -= p * c.a->invMass;
            c.a->rigid->angularVelocity -= cross(armA, p) * c.a->invInertia;
        }
    };
    float invMass = c.a->invMass + c.b->invMass;

    // Clamp the running total, not the step, so iterations can take impulse back.
    float vn = dot(relativeVelocity(), c.normal);
    float total = std::max(c.normalImpulse + (c.bounce - vn) / invMass, 0.0f);
    apply(c.normal * (total - c.normalImpulse));
    c.normalImpulse = total;

    // Coulomb friction, limited by how hard the surfaces are pressed together.
    Vec3 v = relativeVelocity();
    Vec3 slide = v - c.normal * dot(v, c.normal);
    float invTangent = invMass + dot(armA, armA) * c.a->invInertia + dot(armB, armB) * c.b->invInertia;
    Vec3 wanted = c.frictionImpulse - slide * (1 / invTangent);
    float limit = c.friction * c.normalImpulse, size = length(wanted);
    if (size > limit) wanted *= size > 0 ? limit / size : 0;
    apply(wanted - c.frictionImpulse);
    c.frictionImpulse = wanted;
}

void Physics::step(Registry& registry, float dt) {
    bodies_.clear();
    contacts_.clear();
    constraints_.clear();

    registry.each<Transform, Collider>([&](Entity e, Transform& t, Collider& c) {
        RigidBody* r = registry.tryGet<RigidBody>(e);
        float invMass = r ? r->inverseMass : 0;
        bool sphere = c.shape == Collider::Shape::Sphere;
        if (r && invMass > 0) r->velocity += gravity * dt;
        Vec3 half = sphere ? Vec3{c.radius, c.radius, c.radius} : c.half;
        float invInertia = sphere && c.radius > 0 ? 2.5f * invMass / (c.radius * c.radius) : 0;
        bodies_.push_back({e, &t, &c, r, t.position - half, t.position + half, invMass, invInertia});
    });

    // Sweep and prune: sorted by min x, a body only overlaps its neighbours.
    std::sort(bodies_.begin(), bodies_.end(), [](const Body& a, const Body& b) {
        return a.min.x != b.min.x ? a.min.x < b.min.x : a.entity.index < b.entity.index;
    });
    for (size_t i = 0; i < bodies_.size(); ++i) {
        Body& a = bodies_[i];
        for (size_t j = i + 1; j < bodies_.size() && bodies_[j].min.x < a.max.x; ++j) {
            Body& b = bodies_[j];
            if (a.invMass + b.invMass == 0) continue;
            if (a.min.y >= b.max.y || b.min.y >= a.max.y || a.min.z >= b.max.z || b.min.z >= a.max.z) continue;
            Contact hit{a.entity, b.entity, {}, 0, a.collider->trigger || b.collider->trigger, 0};
            if (!collide(a, b, hit)) continue;
            Vec3 v = (b.rigid ? b.rigid->velocity : Vec3{}) - (a.rigid ? a.rigid->velocity : Vec3{});
            float approach = -dot(v, hit.normal);
            hit.speed = std::max(approach, 0.0f);
            contacts_.push_back(hit);
            if (hit.trigger) continue;
            float restitution = std::max(a.rigid ? a.rigid->restitution : 0, b.rigid ? b.rigid->restitution : 0);
            float fa = a.rigid ? a.rigid->friction : 1, fb = b.rigid ? b.rigid->friction : 1;
            constraints_.push_back({&a, &b, hit.normal, hit.depth, std::sqrt(fa * fb),
                                    approach > kBounceSpeed ? approach * restitution : 0, 0, {}});
        }
    }

    for (int i = 0; i < iterations; ++i)
        for (Constraint& c : constraints_) solve(c);

    for (Body& b : bodies_) {
        if (!b.rigid) continue;
        b.transform->position += b.rigid->velocity * dt;
        Vec3 w = b.rigid->angularVelocity;
        if (float speed = length(w); b.invInertia > 0 && speed > 1e-5f)
            b.transform->rotation = normalize(Quat::axisAngle(w, speed * dt) * b.transform->rotation);
    }
    for (Constraint& c : constraints_) {
        float push = std::max(c.depth - kSlop, 0.0f) * kCorrection / (c.a->invMass + c.b->invMass);
        c.a->transform->position -= c.normal * (push * c.a->invMass);
        c.b->transform->position += c.normal * (push * c.b->invMass);
    }
}

}  // namespace kiln
