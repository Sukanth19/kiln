#pragma once
#include "components.h"
#include "ecs.h"
#include <vector>

namespace kiln {

struct Contact {
    Entity a, b;
    Vec3 normal;  // points from a to b
    float depth = 0;
    bool trigger = false;
    float speed = 0;  // how fast they hit each other
    Vec3 position;    // where it is deepest
};

/// Where two shapes touch: up to four points that share a normal.
struct Manifold {
    struct Point {
        Vec3 position;
        float depth;  // negative: a small gap that could close in this step
    };
    Vec3 normal;  // points from a to b
    Point points[4];
    int count = 0;
};

/// Impulse based rigid bodies: sweep and prune, then an iterative solver.
class Physics {
public:
    Vec3 gravity{0, -20, 0};
    int iterations = 10;

    void step(Registry& registry, float dt);
    /// Everything that touched during the last step, triggers included.
    const std::vector<Contact>& contacts() const { return contacts_; }

    static bool collide(const Transform& a, const Collider& ca, const Transform& b, const Collider& cb, Manifold& out);

private:
    struct Body {
        Entity entity;
        Transform* transform;
        Collider* collider;
        RigidBody* rigid;  // null for static
        Vec3 min, max;
        float invMass;
        Vec3 axes[3];      // of the body, in world space
        Vec3 invInertia;   // around those axes
        Vec3 push, turn;   // corrects overlap, without adding speed

        Vec3 spin(Vec3 torque) const;  // inverse inertia * torque
    };
    struct Point {
        Vec3 armA, armB;  // from the centres
        float depth, bounce;
        // For the normal and the two tangents: the lever to each body, how much
        // an impulse of 1 spins them, and the impulse that changes the speed by 1.
        Vec3 leverA[3], leverB[3], spinA[3], spinB[3];
        float mass[3];
        float impulse[3], pushImpulse;
    };
    struct Constraint {
        Body *a, *b;
        Vec3 directions[3];  // the normal, from a to b, and two tangents
        float friction;
        Point points[4];
        int count;
    };
    void addConstraint(Body& a, Body& b, const Manifold& m, float dt, float& speed);
    void reuseImpulses(Constraint& c) const;
    static float speedAlong(const Constraint& c, const Point& p, int direction);
    static void apply(Constraint& c, const Point& p, int direction, float impulse);
    static void solve(Constraint& c);
    static void separate(Constraint& c);

    std::vector<Body> bodies_;
    std::vector<Contact> contacts_;
    std::vector<Constraint> constraints_;

    /// Impulses of the last step, sorted by pair. Starting from them is what
    /// lets tall stacks stand still.
    struct Memory {
        Entity a, b;
        Vec3 armA, armB, frictionImpulse;
        float normalImpulse;
    };
    std::vector<Memory> memory_;
};

}  // namespace kiln
