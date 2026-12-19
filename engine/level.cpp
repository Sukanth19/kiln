#include "level.h"
#include <stdexcept>

namespace kiln {
namespace {
std::vector<Field> grouped(std::string group, std::vector<Field> fields) {
    for (Field& f : fields) f.group = group;
    return fields;
}
}  // namespace

const std::vector<Field>& Level::moverFields() {
    using T = Field::Type;
    static const std::vector<Field> fields = grouped("moving", {
        {"to", T::Vec3, "", "moves back and forth between its position and this point"},
        {"speed", T::Number, "3", "units per second while moving"},
        {"pause", T::Number, "1.5", "seconds of rest at each end"},
    });
    return fields;
}

const Field& Level::rotationField() {
    static const Field field{"rotation", Field::Type::Vec3, "0,0,0", "degrees around x, y and z", -1e6f};
    return field;
}

const std::vector<Field>& Level::scriptFields() {
    using T = Field::Type;
    static const std::vector<Field> fields = {
        {"name", T::Text, "", "scripts find it with find(\"name\")"},
        {"script", T::Script, "", "a lua file from the scripts folder"},
    };
    return fields;
}

const std::vector<Kind>& Level::basicKinds() {
    using T = Field::Type;
    static const std::vector<Kind> kinds = [] {
        const std::vector<Field> look = grouped("look", {
            {"color", T::Color, "0.7,0.7,0.75", "surface colour, tints the texture"},
            {"texture", T::Texture, "", "a png from the textures folder"},
            {"roughness", T::Number, "0.7", "0 is shiny, 1 is matte"},
            {"glow", T::Number, "0", "light of its own"},
        });
        const std::vector<Field> body = grouped("physics", {
            {"mass", T::Number, "0", "0 never moves, anything else falls and can be pushed"},
            {"friction", T::Number, "0.6", "grip, for things with mass"},
            {"bounce", T::Number, "0", "0 is dead, 1 loses no speed"},
            {"upright", T::Flag, "", "for things with mass: never rolls or tips over"},
            {"trigger", T::Flag, "", "lets things through, but scripts notice the touch"},
        });
        auto join = [](std::vector<Field> a, const std::vector<Field>& b) {
            a.insert(a.end(), b.begin(), b.end());
            return a;
        };
        return std::vector<Kind>{
            {"box", "solid box, static unless it has mass",
             join(join(join(join({{"size", T::Vec3, "1,1,1", "width, height, depth"}, rotationField()}, look),
                            {{"tile", T::Number, "2", "units until the texture repeats", 0.05f, "look"}}), body), moverFields())},
            {"sphere", "solid ball, static unless it has mass",
             join(join({{"radius", T::Number, "0.5", "", 0.05f}}, look), body)},
            {"mesh", "a model from the meshes folder, without collision",
             join({{"mesh", T::Mesh, "cube", "file name without .obj"}, {"size", T::Vec3, "1,1,1", "scale"}, rotationField()}, look)},
            {"light", "point light",
             {{"color", T::Color, "1,0.9,0.7", ""},
              {"strength", T::Number, "1", "multiplies the colour"},
              {"radius", T::Number, "8", "how far it reaches", 0.1f}}},
            {"emitter", "a stream of particles: fire, smoke, sparks",
             {{"rate", T::Number, "30", "particles per second"},
              rotationField(),
              {"color", T::Color, "0.9,0.9,0.9", ""},
              {"glow", T::Flag, "", "they shine, like sparks"},
              {"spread", T::Number, "0.3", "0 all go one way, 1 in every direction"},
              {"speed", T::Number, "3", "units per second"},
              {"size", T::Number, "0.12", "radius", 0.01f},
              {"life", T::Number, "0.8", "seconds", 0.05f},
              {"gravity", T::Number, "6", "0 floats, less than 0 rises", -100}}},
            {"camera", "where the view starts when playing",
             {{"look", T::Vec3, "0,0,0", "the point it looks at"}}},
            {"empty", "nothing to see, a place for a script", {}},
        };
    }();
    return kinds;
}

bool Level::takesTexture(const std::string& kind) { return kind == "box" || kind == "sphere" || kind == "mesh"; }

void Level::populate(const std::vector<EntityDesc>& scene, AssetSource& assets) {
    for (const EntityDesc& d : scene) entities.push_back(add(d, assets));
}

Entity Level::add(const EntityDesc& d, AssetSource& assets) {
    Entity e = registry.create();
    Quat rotation;
    try {
        rotation = fromDegrees(d.vec3("rotation", {}));
        if (!spawn(e, d, assets))
            throw std::runtime_error("line " + std::to_string(d.line) + ": unknown kind '" + d.kind + "'");
    } catch (...) {
        registry.destroy(e);
        throw;
    }
    if (!registry.has<Transform>(e)) registry.add(e, Transform::at(d.position));
    Transform& t = registry.get<Transform>(e);
    t.rotation = t.prevRotation = rotation;
    const std::string *name = d.find("name"), *script = d.find("script");
    registry.add(e, Tag{d.kind, name ? *name : "", script ? *script : ""});
    return e;
}

bool Level::addMover(Entity e, const EntityDesc& d) {
    if (!d.has("to")) return false;
    registry.add(e, Mover{d.position, d.vec3("to", {}), d.number("speed", 3), d.number("pause", 1.5f), 0});
    RigidBody body;
    body.inverseMass = 0;
    registry.add(e, body);
    return true;
}

bool Level::spawn(Entity e, const EntityDesc& d, AssetSource& assets) {
    const std::string* texture = d.find("texture");
    Material material;
    material.color = d.vec3("color", texture ? Vec3{1, 1, 1} : Vec3{0.7f, 0.7f, 0.75f});
    material.roughness = d.number("roughness", 0.7f);
    material.emissive = d.number("glow", 0);
    if (texture) material.texture = assets.texture(*texture);
    const float mass = d.number("mass", 0);
    auto addBody = [&] {
        if (mass <= 0) return;
        RigidBody body;
        body.inverseMass = 1 / mass;
        body.friction = d.number("friction", 0.6f);
        body.restitution = d.number("bounce", 0);
        body.upright = d.has("upright");
        registry.add(e, body);
    };

    if (d.kind == "box") {
        Vec3 size = d.vec3("size", {1, 1, 1});
        if (texture) material.tile = std::max(d.number("tile", 2), 0.05f);
        else if (mass <= 0) material.grid = 0.18f;
        registry.add(e, Transform::at(d.position, size));
        registry.add(e, Collider::box(size, d.has("trigger")));
        registry.add(e, MeshRenderer{assets.mesh("cube"), material});
        if (!addMover(e, d)) addBody();
    } else if (d.kind == "sphere") {
        float radius = d.number("radius", 0.5f);
        if (mass > 0 && !texture) material.grid = -1;  // a stripe, so you can see it roll
        registry.add(e, Transform::at(d.position, Vec3{2, 2, 2} * radius));
        registry.add(e, Collider::sphere(radius, d.has("trigger")));
        registry.add(e, MeshRenderer{assets.mesh("sphere"), material});
        addBody();
    } else if (d.kind == "mesh") {
        const std::string* name = d.find("mesh");
        registry.add(e, Transform::at(d.position, d.vec3("size", {1, 1, 1})));
        registry.add(e, MeshRenderer{assets.mesh(name ? *name : "cube"), material});
    } else if (d.kind == "light") {
        registry.add(e, Transform::at(d.position));
        registry.add(e, PointLight{d.vec3("color", {1, 0.9f, 0.7f}) * d.number("strength", 1), d.number("radius", 8)});
    } else if (d.kind == "emitter") {
        Emitter emitter{burstFrom(d), std::max(d.number("rate", 30), 0.0f), 0};
        emitter.burst.spread = std::clamp(d.number("spread", 0.3f), 0.0f, 1.0f);
        emitter.burst.count = 1;
        registry.add(e, emitter);
    } else if (d.kind == "camera") {
        d.vec3("look", {});  // only checks it
    } else if (d.kind != "empty") {
        return false;
    }
    return true;
}

Burst Level::burstFrom(const EntityDesc& d) {
    Burst b;
    b.count = int(std::clamp(d.number("count", 16), 0.0f, 500.0f));
    b.color = d.vec3("color", b.color);
    b.direction = d.vec3("direction", b.direction);
    b.spread = std::clamp(d.number("spread", b.spread), 0.0f, 1.0f);
    b.speed = d.number("speed", b.speed);
    b.size = std::clamp(d.number("size", b.size), 0.0f, 10.0f);
    b.life = std::clamp(d.number("life", b.life), 0.01f, 30.0f);
    b.gravity = d.number("gravity", b.gravity);
    b.glow = d.number("glow", 0) > 0;
    return b;
}

void Level::moveParticles(float dt) {
    particles.update(dt);
    registry.each<Transform, Emitter>([&](Entity, Transform& t, Emitter& e) {
        Burst burst = e.burst;
        burst.direction = rotate(t.rotation, {0, 1, 0});
        e.due = std::min(e.due + std::max(e.rate, 0.0f) * dt, 100.0f);
        for (; e.due >= 1; e.due -= 1) particles.emit(t.position, burst);
    });
}

void Level::raiseDust() {
    int left = 8;  // a falling wall has many contacts
    for (const Contact& c : physics.contacts()) {
        if (c.trigger || c.speed < 3 || left-- <= 0) continue;
        Burst dust;
        dust.count = std::min(int(c.speed), 10);
        dust.color = {0.80f, 0.78f, 0.74f};
        dust.speed = std::min(0.8f + c.speed * 0.15f, 3.0f);
        dust.size = 0.16f;
        dust.life = 0.7f;
        dust.gravity = -0.5f;
        particles.emit(c.position, dust);
    }
}

void Level::rememberTransforms() {
    registry.each<Transform>([](Entity, Transform& t) {
        t.prevPosition = t.position;
        t.prevRotation = t.rotation;
    });
}

void Level::moveMovers(float dt) {
    registry.each<Transform, RigidBody, Mover>([&](Entity, Transform& t, RigidBody& b, Mover& m) {
        b.velocity = {};
        if (m.rest > 0) {
            m.rest -= dt;
            return;
        }
        Vec3 d = m.to - t.position;
        float distance = length(d);
        if (distance < 1e-3f) {
            std::swap(m.from, m.to);
            m.rest = m.pause;
        } else {
            b.velocity = d * (std::min(m.speed, distance / dt) / distance);
        }
    });
}

}  // namespace kiln
