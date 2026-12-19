#pragma once
#include "components.h"
#include "ecs.h"
#include "particles.h"
#include "physics.h"
#include "scene_file.h"
#include <string>
#include <vector>

namespace kiln {

/// Describes one key of an entity kind. The inspector is built from these, so
/// a game gets editor support by listing what its entities understand.
struct Field {
    enum class Type { Number, Vec3, Color, Flag, Text, Mesh, Texture, Script };
    std::string key;
    Type type;
    std::string fallback;  // shown while the key is not set; empty: optional
    std::string help;
    float min = 0;         // for Number
    std::string group = "";  // heading in the inspector, empty: at the top
};
struct Kind {
    std::string name, help;
    std::vector<Field> fields;
};

/// Moves back and forth between two points, resting at each end.
struct Mover {
    Vec3 from, to;
    float speed = 3, pause = 1.5f, rest = 0;
};

/// What an entity is called, for scripts to find it.
struct Tag {
    std::string kind, name, script;
};

/// Turns file names into handles. Throws std::runtime_error for missing files.
class AssetSource {
public:
    virtual ~AssetSource() = default;
    virtual MeshHandle mesh(const std::string& name) = 0;
    virtual TextureHandle texture(const std::string& name) = 0;
};

/// The entities of one scene plus their physics. Knows nothing about windows.
/// Games derive from it to add their own kinds and rules.
class Level {
public:
    virtual ~Level() = default;

    Registry registry;
    Physics physics;
    Particles particles;
    /// entities[i] was made from line i of the scene.
    std::vector<Entity> entities;

    /// Throws std::runtime_error for kinds and values that make no sense.
    void populate(const std::vector<EntityDesc>& scene, AssetSource& assets);

    /// Adds one more entity while running.
    Entity add(const EntityDesc& d, AssetSource& assets);

    /// The steps that every simulation needs, in the order to call them.
    void rememberTransforms();  // what rendering blends from
    void moveMovers(float dt);
    void moveParticles(float dt);  // and lets emitters emit

    /// A little dust where things hit each other, after the physics step.
    void raiseDust();
    /// Reads the keys of an emitter. Also used for bursts from scripts.
    static Burst burstFrom(const EntityDesc& d);

    static const std::vector<Kind>& basicKinds();
    static bool takesTexture(const std::string& kind);
    static const std::vector<Field>& moverFields();
    static const Field& rotationField();
    /// `name` and `script`, for entities of a game that runs scripts.
    static const std::vector<Field>& scriptFields();

protected:
    /// Adds the components for a kind. Returns false if it is unknown.
    virtual bool spawn(Entity e, const EntityDesc& d, AssetSource& assets);
    /// Makes it a moving platform if it has a `to` key. True if it did.
    bool addMover(Entity e, const EntityDesc& d);
};

}  // namespace kiln
