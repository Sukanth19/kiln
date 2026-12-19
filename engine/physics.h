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
};

/// Impulse based rigid bodies: sweep and prune, then an iterative solver.
class Physics {
public:
    Vec3 gravity{0, -20, 0};
    int iterations = 10;

    void step(Registry& registry, float dt);
    /// Everything that touched during the last step, triggers included.
    const std::vector<Contact>& contacts() const { return contacts_; }

private:
    struct Body {
        Entity entity;
        Transform* transform;
        Collider* collider;
        RigidBody* rigid;  // null for static
        Vec3 min, max;
        float invMass, invInertia;
    };
    struct Constraint {
        Body *a, *b;
        Vec3 normal;
        float depth, friction, bounce;
        float normalImpulse = 0;
        Vec3 frictionImpulse;
    };
    static bool collide(const Body& a, const Body& b, Contact& out);
    void solve(Constraint& c);

    std::vector<Body> bodies_;
    std::vector<Contact> contacts_;
    std::vector<Constraint> constraints_;
};

}  // namespace kiln
