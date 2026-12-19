#include "bot.h"
#include "document.h"
#include "game_type.h"
#include "input.h"
#include "mesh_data.h"
#include "mixer.h"
#include "audio.h"
#include "project.h"
#include "script.h"
#include "world.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace kiln;

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) { std::printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #x); ++failures; } \
    } while (0)

static bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }
static bool near(Vec3 a, Vec3 b, float eps = 1e-3f) { return length(a - b) < eps; }

template <class Fn>
static std::string errorOf(Fn&& fn) {
    try { fn(); } catch (const std::exception& e) { return e.what(); }
    return "";
}

static void testMath() {
    CHECK(near(cross({1, 0, 0}, {0, 1, 0}), {0, 0, 1}));
    Quat q = Quat::axisAngle({0, 1, 0}, kPi / 2);
    CHECK(near(transformPoint(compose({1, 2, 3}, q, {2, 2, 2}), {1, 0, 0}), {1, 2, 1}));
    Mat4 view = lookAt({0, 0, 5}, {0, 0, 0}, {0, 1, 0});
    CHECK(near(transformPoint(view, {0, 0, 0}), {0, 0, -5}));
    Mat4 p = perspective(radians(60), 1.5f, 0.1f, 100);
    CHECK(near(transformPoint(p, {0, 0, -0.1f}).z, -1));
    CHECK(near(transformPoint(p, {0, 0, -100}).z, 1));
    CHECK(near(normalize(Vec3{}), {}));
}

static void testEcs() {
    struct A { int v = 0; };
    struct B { int v = 0; };
    Registry r;
    Entity e[10];
    for (int i = 0; i < 10; ++i) {
        e[i] = r.create();
        r.add(e[i], A{i});
        if (i % 2) r.add(e[i], B{i * 10});
    }
    int sum = 0;
    r.each<A, B>([&](Entity, A& a, B& b) { CHECK(b.v == a.v * 10); sum += a.v; });
    CHECK(sum == 1 + 3 + 5 + 7 + 9);

    r.destroy(e[3]);
    CHECK(!r.alive(e[3]) && r.count() == 9 && !r.tryGet<A>(e[3]));
    Entity reused = r.create();
    CHECK(reused.index == e[3].index && !(reused == e[3]));
    CHECK(!r.has<A>(reused));                     // nothing left over
    r.destroy(e[3]);                              // a stale handle does nothing
    CHECK(r.alive(reused));
    for (int i : {0, 5, 9}) CHECK(r.get<A>(e[i]).v == i);  // survived the swap

    int visited = 0;
    r.each<A>([&](Entity x, A&) { ++visited; r.destroy(x); });
    CHECK(visited == 9 && r.count() == 1);
}

static Entity addBody(Registry& r, Vec3 p, Collider c, bool isDynamic) {
    Entity e = r.create();
    r.add(e, Transform::at(p));
    r.add(e, c);
    if (isDynamic) r.add(e, RigidBody{});
    return e;
}

static void testPhysics() {
    constexpr float dt = 1.0f / 120;
    {   // a ball and a stack of boxes come to rest on the floor
        Registry r;
        Physics physics;
        addBody(r, {0, -0.5f, 0}, Collider::box({40, 1, 40}), false);
        Entity ball = addBody(r, {5, 3, 0}, Collider::sphere(0.5f), true);
        Entity box[4];
        for (int i = 0; i < 4; ++i) box[i] = addBody(r, {0, 0.6f + float(i) * 1.1f, 0}, Collider::box({1, 1, 1}), true);
        for (int i = 0; i < 600; ++i) physics.step(r, dt);
        CHECK(near(r.get<Transform>(ball).position, {5, 0.5f, 0}, 0.02f));
        for (int i = 0; i < 4; ++i) {
            CHECK(near(r.get<Transform>(box[i]).position, {0, 0.5f + float(i), 0}, 0.06f));
            CHECK(length(r.get<RigidBody>(box[i]).velocity) < 0.05f);
        }
    }
    {   // friction turns sliding into rolling: v = w r, and 5/7 of the speed is left
        Registry r;
        Physics physics;
        addBody(r, {0, -0.5f, 0}, Collider::box({200, 1, 10}), false);
        Entity ball = addBody(r, {0, 0.5f, 0}, Collider::sphere(0.5f), true);
        r.get<RigidBody>(ball).velocity = {7, 0, 0};
        for (int i = 0; i < 240; ++i) physics.step(r, dt);
        RigidBody& b = r.get<RigidBody>(ball);
        CHECK(near(b.velocity.x, 5, 0.1f));
        CHECK(near(b.angularVelocity.z, -b.velocity.x / 0.5f, 0.1f));
    }
    {   // equal balls with full bounce swap speeds
        Registry r;
        Physics physics;
        physics.gravity = {};
        Entity a = addBody(r, {-2, 0, 0}, Collider::sphere(0.5f), true);
        Entity b = addBody(r, {0, 0, 0}, Collider::sphere(0.5f), true);
        r.get<RigidBody>(a).velocity = {4, 0, 0};
        r.get<RigidBody>(a).restitution = 1;
        for (int i = 0; i < 120; ++i) physics.step(r, dt);
        CHECK(near(r.get<RigidBody>(a).velocity, {}, 0.01f));
        CHECK(near(r.get<RigidBody>(b).velocity, {4, 0, 0}, 0.01f));
    }
    {   // triggers report but do not push
        Registry r;
        Physics physics;
        physics.gravity = {};
        addBody(r, {0, 0, 0}, Collider::box({1, 1, 1}, true), false);
        Entity ball = addBody(r, {-3, 0, 0}, Collider::sphere(0.5f), true);
        r.get<RigidBody>(ball).velocity = {6, 0, 0};
        int touching = 0;
        for (int i = 0; i < 120; ++i) {
            physics.step(r, dt);
            touching += !physics.contacts().empty();
        }
        CHECK(touching > 10 && near(r.get<RigidBody>(ball).velocity, {6, 0, 0}));
    }
    {   // sweep and prune finds exactly the pairs that a brute force check finds
        Registry r;
        Physics physics;
        physics.gravity = {};
        std::vector<Vec3> at;
        unsigned seed = 7;
        auto random = [&] { seed = seed * 1103515245u + 12345u; return float(seed >> 16 & 0x7fff) / 32768.0f * 8; };
        for (int i = 0; i < 200; ++i) {
            float x = random(), y = random(), z = random();
            at.push_back({x, y, z});
            addBody(r, at.back(), Collider::sphere(0.5f), true);
        }
        size_t expected = 0;
        for (size_t i = 0; i < at.size(); ++i)
            for (size_t j = i + 1; j < at.size(); ++j) expected += length(at[i] - at[j]) < 1.0f;
        physics.step(r, dt);
        CHECK(expected > 20 && physics.contacts().size() == expected);
    }
}

static float tilt(Registry& r, Entity e) {  // degrees between its own up and the real one, 0 to 90
    const Quat q = r.get<Transform>(e).rotation;
    float best = 0;
    for (Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) best = std::max(best, std::fabs(rotate(q, axis).y));
    return std::acos(std::min(best, 1.0f)) * 180 / kPi;
}

static void testRotation() {
    constexpr float dt = 1.0f / 120;
    for (Vec3 d : {Vec3{0, 0, 0}, {10, 20, 30}, {-80, 170, -100}, {90, 35, 0}, {-90, 40, 0}, {15, -120, 89}}) {
        const Quat q = fromDegrees(d), back = fromDegrees(toDegrees(q));
        for (Vec3 v : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) {
            CHECK(near(rotate(q, v), rotate(back, v), 2e-3f));
            CHECK(near(rotate(q, v), transformPoint(compose({}, q, {1, 1, 1}), v), 1e-5f));
            CHECK(near(rotate(conjugate(q), rotate(q, v)), v, 1e-5f));
        }
    }
    {   // shapes: known overlaps, the same from both sides
        const Transform floor = Transform::at({0, -1, 0});
        Transform box = Transform::at({0, 0.49f, 0});
        Manifold m, n;
        CHECK(Physics::collide(floor, Collider::box({20, 2, 20}), box, Collider::box({1, 1, 1}), m));
        CHECK(m.count == 4 && near(m.normal, {0, 1, 0}) && near(m.points[0].depth, 0.01f));
        CHECK(Physics::collide(box, Collider::box({1, 1, 1}), floor, Collider::box({20, 2, 20}), n));
        CHECK(n.count == 4 && near(n.normal, {0, -1, 0}));
        box.rotation = fromDegrees({0, 0, 45});  // stands on an edge, half a diagonal high
        box.position.y = 0.70f;
        CHECK(Physics::collide(floor, Collider::box({20, 2, 20}), box, Collider::box({1, 1, 1}), m) && m.count == 2);
        CHECK(near(m.points[0].depth, 0.0071f, 1e-3f));
        box.position.y = 0.72f;
        CHECK(!Physics::collide(floor, Collider::box({20, 2, 20}), box, Collider::box({1, 1, 1}), m));
        // Two beams that cross with their edges.
        Transform low = Transform::at({}), high = Transform::at({0.3f, 1.40f, -0.2f});
        low.rotation = fromDegrees({45, 0, 0});
        high.rotation = fromDegrees({0, 90, 0}) * fromDegrees({45, 0, 0});
        CHECK(Physics::collide(low, Collider::box({6, 1, 1}), high, Collider::box({6, 1, 1}), m));
        CHECK(m.count == 1 && near(m.normal, {0, 1, 0}) && near(m.points[0].position, {0.3f, 0.7f, 0}, 0.02f));
        CHECK(near(m.points[0].depth, 0.0142f, 1e-3f));
        // A ball on a slope.
        Transform slope = Transform::at({});
        slope.rotation = fromDegrees({0, 0, 30});
        const Vec3 up = rotate(slope.rotation, {0, 1, 0});
        CHECK(Physics::collide(slope, Collider::box({10, 1, 4}), Transform::at(up * 0.95f), Collider::sphere(0.5f), m));
        CHECK(near(m.normal, up) && near(m.points[0].depth, 0.05f));
    }
    {   // a box slides down a steep slope, and stays on a flat enough one
        for (float degrees : {20.0f, 40.0f}) {
            Registry r;
            Physics physics;
            Entity slope = addBody(r, {}, Collider::box({60, 1, 10}), false);
            Entity box = addBody(r, {}, Collider::box({1, 1, 1}), true);
            r.get<RigidBody>(box).friction = 0.36f;  // 0.6 with the slope, which holds up to 31 degrees
            for (Entity e : {slope, box}) r.get<Transform>(e).rotation = fromDegrees({0, 0, degrees});
            const Vec3 start = rotate(r.get<Transform>(slope).rotation, {0, 1, 0});
            r.get<Transform>(box).position = start;
            for (int i = 0; i < 120; ++i) physics.step(r, dt);
            const float moved = length(r.get<Transform>(box).position - start);
            const float a = radians(degrees), expected = 0.5f * 20 * (std::sin(a) - 0.6f * std::cos(a));
            if (degrees < 31) CHECK(moved < 0.02f);
            else CHECK(near(moved, expected, 0.1f));
        }
    }
    {   // dropped on a corner, a box ends up flat on a side
        Registry r;
        Physics physics;
        addBody(r, {0, -0.5f, 0}, Collider::box({40, 1, 40}), false);
        std::vector<Entity> boxes;
        for (int i = 0; i < 12; ++i) {
            boxes.push_back(addBody(r, {float(i % 4) * 4 - 6, 3, float(i / 4) * 4 - 4}, Collider::box({1, 1, 1}), true));
            r.get<Transform>(boxes.back()).rotation = fromDegrees({17.0f * float(i), 31.0f * float(i), 23.0f * float(i)});
        }
        for (int i = 0; i < 960; ++i) physics.step(r, dt);
        for (Entity e : boxes) {
            CHECK(tilt(r, e) < 0.5f && near(r.get<Transform>(e).position.y, 0.5f, 0.02f));
            CHECK(length(r.get<RigidBody>(e).velocity) < 0.02f && length(r.get<RigidBody>(e).angularVelocity) < 0.05f);
        }
    }
    {   // pushed at the top it tips over, unless it is upright
        for (bool upright : {false, true}) {
            Registry r;
            Physics physics;
            addBody(r, {0, -0.5f, 0}, Collider::box({40, 1, 40}), false);
            Entity post = addBody(r, {0, 1.5f, 0}, Collider::box({0.6f, 3, 0.6f}), true);
            r.get<RigidBody>(post).upright = upright;
            Entity ball = addBody(r, {-3, 2.6f, 0}, Collider::sphere(0.4f), true);
            r.get<RigidBody>(ball).velocity = {14, 0, 0};
            for (int i = 0; i < 480; ++i) physics.step(r, dt);
            CHECK(near(r.get<Transform>(post).position.y, upright ? 1.5f : 0.3f, 0.02f));
        }
    }
    {   // a spin in the air stays what it was
        Registry r;
        Physics physics;
        physics.gravity = {};
        Entity box = addBody(r, {}, Collider::box({1, 1, 1}), true);
        r.get<RigidBody>(box).angularVelocity = {0, kPi, 0};
        for (int i = 0; i < 60; ++i) physics.step(r, dt);
        CHECK(near(rotate(r.get<Transform>(box).rotation, {1, 0, 0}), {0, 0, -1}, 0.01f));
    }
}

static void testFiles() {
    std::istringstream good("# comment\n\nbox 1 2 3 size=4,5,6 speed=1.5 # more\n");
    auto scene = parseScene(good);
    CHECK(scene.size() == 1 && scene[0].kind == "box" && scene[0].line == 3);
    CHECK(near(scene[0].vec3("size", {}), {4, 5, 6}) && near(scene[0].number("speed", 0), 1.5f));
    CHECK(near(scene[0].number("missing", 9), 9));
    std::istringstream noPosition("gem 0 0 0\ngem 1 2\n"), badValue("gem 0 0 0 size=1,2");
    CHECK(errorOf([&] { parseScene(noPosition); }).find("line 2") == 0);
    auto bad = parseScene(badValue);
    CHECK(errorOf([&] { bad[0].vec3("size", {}); }).find("line 1") == 0);

    std::istringstream quad("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    MeshData mesh = parseObj(quad);
    CHECK(mesh.vertices.size() == 6 && near(mesh.vertices[0].normal, {0, 0, 1}));
    std::istringstream outOfRange("v 0 0 0\nf 1 2 3\n");
    CHECK(errorOf([&] { parseObj(outOfRange); }).find("line 2") == 0);

    // Built in meshes: wound counter clockwise seen from outside, or they get culled.
    for (const MeshData& m : {makeCube(), makeSphere()})
        for (size_t i = 0; i < m.vertices.size(); i += 3) {
            const Vertex* v = &m.vertices[i];
            Vec3 face = cross(v[1].position - v[0].position, v[2].position - v[0].position);
            if (length(face) > 1e-6f) CHECK(dot(face, v[0].normal) > 0);
        }
}

static void testInput() {
    Input input;
    input.bind("jump", {SDL_SCANCODE_SPACE, SDL_SCANCODE_J});
    input.bind("left", {SDL_SCANCODE_A});
    input.bind("right", {SDL_SCANCODE_D});
    auto key = [&](SDL_Scancode code, bool isDown) {
        SDL_Event e{};
        e.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = code;
        input.handle(e);
    };
    key(SDL_SCANCODE_J, true);
    key(SDL_SCANCODE_A, true);
    CHECK(input.held("jump") && input.pressed("jump") && !input.held("unknown"));
    CHECK(near(input.axis("left", "right"), -1));
    input.beginFrame();
    CHECK(input.held("jump") && !input.pressed("jump"));  // only new on the first frame
    key(SDL_SCANCODE_J, false);
    CHECK(!input.held("jump"));
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    input.handle(lost);
    CHECK(!input.held("left"));
}

/// Every file exists, except the one called missing.
static struct : AssetSource {
    MeshHandle mesh(const std::string&) override { return 0; }
    TextureHandle texture(const std::string& name) override {
        if (name == "missing") throw std::runtime_error("no texture " + name);
        return 7;
    }
} noFiles;

static void testTextures() {
    Level level;
    EntityDesc box;
    box.kind = "box";
    box.set("texture", "bricks");
    Material m = level.registry.get<MeshRenderer>(level.add(box, noFiles)).material;
    CHECK(m.texture == 7 && m.tile == 2 && m.color == (Vec3{1, 1, 1}) && m.grid == 0);
    box.set("texture", "missing");
    size_t before = level.registry.count();
    CHECK(!errorOf([&] { level.add(box, noFiles); }).empty() && level.registry.count() == before);

    std::istringstream obj("v 0 0 0\nv 1 0 0\nv 1 1 0\nvt 0 0\nvt 1 0\nvt 1 0.75\nvn 0 0 1\nf 1/1/1 2/2/1 3/3/1\nf 1/1 2/2 3/3\nf 1//1 2//1 3//1\n");
    MeshData mesh = parseObj(obj);
    CHECK(mesh.vertices.size() == 9 && near(mesh.vertices[2].u, 1) && near(mesh.vertices[2].v, 0.25f));
    CHECK(near(mesh.vertices[5].v, 0.25f) && near(mesh.vertices[5].normal, {0, 0, 1}) && near(mesh.vertices[8].v, 0));
    for (const Vertex& v : makeCube().vertices) CHECK((v.u == 0 || v.u == 1) && (v.v == 0 || v.v == 1));
}

static void testRoundTrip() {
    const std::string text = "# top\n\nbox 1 -0.5 2.25 size=4,5,6 color=1,0,0  # note\n\n# two\ngem 0 0 0\n";
    std::istringstream in(text);
    auto scene = parseScene(in);
    std::ostringstream out;
    writeScene(out, scene);
    CHECK(out.str() == text);
    CHECK(formatNumber(-0.0001f) == "0" && formatNumber(100) == "100" && formatNumber(1.12345f) == "1.123");
}

static void testDocument(const std::string& folder) {
    const std::string path = folder + "/doc.scene";
    std::ofstream(path) << "box 0 0 0\nbox 1 0 0 mass=1\n";
    Document doc;
    doc.open(path);
    CHECK(!doc.dirty() && doc.entities().size() == 2 && !doc.canUndo());
    doc.select({1});
    for (int i = 1; i <= 5; ++i) doc.edit()->position.y = float(i);  // one drag
    doc.endEdit();
    CHECK(doc.dirty() && doc.selection()->position.y == 5);
    doc.undo();
    CHECK(!doc.dirty() && !doc.canUndo() && doc.canRedo());
    doc.redo();
    doc.duplicate();
    CHECK(doc.entities().size() == 3 && doc.selected() == std::vector<int>{2} && doc.selection()->position.x == 2);
    doc.beginEdit();
    doc.endEdit();  // nothing changed, so nothing to undo
    doc.undo();
    CHECK(doc.entities().size() == 2 && doc.selected() == std::vector<int>{1});  // as it was before
    doc.save();
    CHECK(!doc.dirty() && loadScene(path) == doc.entities());
    auto good = doc.entities();
    doc.select({0});
    doc.add({"bad", {}, {}, "", "", 0});
    doc.reject(good);
    CHECK(doc.entities() == good && !doc.dirty() && doc.selected() == std::vector<int>{0});
    doc.undo();
    CHECK(doc.entities()[1].position.y == 0);
    doc.select({0});
    doc.removeSelected();
    CHECK(doc.entities().size() == 1 && doc.entities()[0].has("mass"));
}

static void testGroups(const std::string& folder) {
    const std::string path = folder + "/groups.scene";
    std::ofstream(path) << "box 0 0 0\nbox 2 0 0 to=2,4,0\nsphere 4 0 0\nlight 9 9 9\n";
    Document doc;
    doc.open(path);
    using Indices = std::vector<int>;
    auto groupAt = [&](size_t i) {
        const std::string* g = doc.entities()[i].find("group");
        return g ? *g : "";
    };
    doc.group();  // nothing selected, nothing happens
    doc.select({0});
    doc.group();
    CHECK(!doc.dirty() && !doc.canUndo());
    doc.toggle({2});
    doc.toggle({1});
    CHECK((doc.selected() == Indices{0, 1, 2}) && !doc.selection() && doc.pivot().x == 2 && !doc.edit());
    doc.group();
    CHECK(doc.selectedGroup() == "group" && groupAt(1) == "group" && groupAt(3).empty());
    CHECK((doc.groupOf(1) == Indices{0, 1, 2}) && doc.groupOf(3) == Indices{3} && doc.groupOf(-1).empty());
    const unsigned revision = doc.revision();
    doc.group();  // it already is one
    CHECK(doc.revision() == revision);

    doc.duplicate();  // of all of it: a new group
    CHECK((doc.selected() == Indices{3, 4, 5}) && doc.selectedGroup() == "group-2" && doc.entities().size() == 7);
    doc.duplicate();
    CHECK(doc.selectedGroup() == "group-3" && doc.entities()[6].position.x == 2);
    doc.undo();
    CHECK(doc.selectedGroup() == "group-2");  // what was selected comes back too
    doc.undo();
    CHECK((doc.selected() == Indices{0, 1, 2}));
    doc.select({1});
    CHECK(doc.selectedGroup().empty());
    doc.duplicate();  // of one member: stays in the group
    CHECK(groupAt(2) == "group" && doc.groupOf(0).size() == 4);
    doc.undo();

    // Many frames of dragging are one step back.
    doc.select({0, 1, 2});
    const Document::Entities before = doc.selectedEntities();
    const auto good = doc.entities();
    for (int i = 1; i <= 5; ++i) {
        Document::Entities next = before;
        for (EntityDesc& d : next) place(d, {0, float(i), 0}, {});
        doc.editAll(next);
    }
    doc.endEdit();
    CHECK(doc.entities()[2].position.y == 5 && doc.entities()[1].vec3("to", {}).y == 9 && doc.entities()[3].position.y == 9);
    doc.undo();
    CHECK(doc.entities() == good);

    doc.ungroup();
    CHECK(groupAt(0).empty() && doc.selected().size() == 3);
    doc.undo();
    doc.replaceSelected({{"empty", {7, 0, 0}, {}, "", "", 0}});
    CHECK(doc.entities().size() == 2 && doc.selection() && doc.selection()->position.x == 7);
    doc.undo();
    doc.select({0, 1, 2});
    doc.removeSelected();
    CHECK(doc.entities().size() == 1 && doc.entities()[0].kind == "light" && doc.selected().empty());
    doc.undo();
    CHECK(doc.entities() == good);
    doc.select({3, 3, 99, -4, 0});
    CHECK((doc.selected() == Indices{0, 3}));
    doc.save();  // the groups are in the file
    Document again;
    again.open(path);
    CHECK(again.groupOf(0).size() == 3);
}

static void testPrefabs(const std::string& folder) {
    Project p = Project::create(folder, "with-prefabs", "lua", "prefab 10 0 0 prefab=lamp rotation=0,90,0 name=first\n"
                                                                "box 0 0 0\nprefab 0 5 0 prefab=pair\n");
    std::filesystem::create_directories(p.folder + "/prefabs");
    writeText(p.prefabPath("lamp"), "box 0 1 0 name=pole\nbox 2 2 0 to=4,2,0 rotation=0,10,0\n");
    writeText(p.prefabPath("pair"), "prefab -1 0 0 prefab=lamp\nprefab 1 0 0 prefab=lamp\n");
    CHECK((p.prefabs() == std::vector<std::string>{"lamp", "pair"}));
    const std::vector<EntityDesc> all = p.scene("main");
    CHECK(all.size() == 7 && std::none_of(all.begin(), all.end(), [](const EntityDesc& d) { return d.kind == "prefab"; }));
    CHECK(near(all[0].position, {10, 1, 0}) && *all[0].find("name") == "first" && *all[3].find("name") == "pole");
    // Turned by 90 degrees, x becomes -z. The points it knows turn too.
    CHECK(near(all[1].position, {10, 2, -2}) && near(all[1].vec3("to", {}), {10, 2, -4}));
    CHECK(std::fabs(all[1].vec3("rotation", {}).y - 100) < 0.01f);
    CHECK(near(all[3].position, {-1, 6, 0}) && near(all[6].position, {3, 7, 0}));
    const Expanded e = expand(loadScene(p.scenePath("main")), [&](const std::string& n) { return p.prefab(n); });
    CHECK((e.owner == std::vector<int>{0, 0, 1, 2, 2, 2, 2}));

    writeText(p.prefabPath("lamp"), "sphere 0 1 0\n");  // changes every copy
    CHECK(p.scene("main").size() == 4 && p.scene("main")[3].kind == "sphere");

    writeText(p.prefabPath("lamp"), "prefab 0 0 0 prefab=pair\n");  // a circle
    CHECK(errorOf([&] { p.scene("main"); }).find("contains itself") != std::string::npos);
    std::string many;
    for (int i = 0; i < 100; ++i) many += "prefab 0 0 0 prefab=b\n";
    writeText(p.prefabPath("b"), many);
    for (char& c : many)
        if (c == 'b') c = 'c';
    CHECK(!errorOf([&] { p.scene("main"); }).empty());
    for (const char* bad : {"prefab 0 0 0\n", "prefab 0 0 0 prefab=nothing\n", "prefab 0 0 0 prefab=../scenes/main\n"}) {
        writeText(p.scenePath("main"), bad);
        CHECK(!errorOf([&] { p.scene("main"); }).empty());
    }

    // Placing something and taking it back leads to where it was.
    EntityDesc d;
    d.kind = "box";
    d.position = {1, 2, 3};
    d.set("rotation", "20,30,40");
    const Quat turn = fromDegrees({10, 70, -35});
    EntityDesc moved = d;
    place(moved, {5, -2, 8}, turn);
    place(moved, -rotate(conjugate(turn), Vec3{5, -2, 8}), conjugate(turn));
    CHECK(near(moved.position, d.position) && length(moved.vec3("rotation", {}) - Vec3{20, 30, 40}) < 0.02f);
}

static void testProjects(const std::string& folder) {
    for (const auto& type : gameTypes()) {
        Project made = Project::create(folder, "my-" + type->id(), type->id(), type->starterScene());
        Project p = Project::load(made.folder);
        CHECK(p.name == made.name && p.game == type->id() && p.scenes() == std::vector<std::string>{"main"});
        auto level = type->load(loadScene(p.scenePath("main")), noFiles);
        CHECK(level->registry.count() > 0 && level->entities.size() == level->registry.count());
        CHECK(!errorOf([&] { Project::create(folder, p.name, type->id(), ""); }).empty());  // taken
        // Every key that the inspector offers has to load with its default.
        std::vector<Kind> kinds = type->kinds();
        for (const Kind& k : Level::basicKinds()) kinds.push_back(k);
        kinds.push_back({"empty", "", Level::scriptFields()});
        for (const Kind& k : kinds) {
            EntityDesc d;
            d.kind = k.name;
            for (const Field& f : k.fields)
                d.set(f.key, !f.fallback.empty() ? f.fallback : f.type == Field::Type::Vec3 ? "1,2,3" : "1");
            CHECK(errorOf([&] { type->load({d}, noFiles); }) == "");
        }
        EntityDesc unknown;
        unknown.kind = "nonsense";
        CHECK(!errorOf([&] { type->load({unknown}, noFiles); }).empty());
    }
    CHECK(!errorOf([&] { Project::create(folder, "../escape", "sandbox", ""); }).empty());
    std::filesystem::create_directories(folder + "/broken");
    std::ofstream(folder + "/broken/project.kiln") << "what is this\n";
    std::vector<std::string> problems;
    CHECK(Project::list(folder, problems).size() == gameTypes().size() && problems.size() == 1);
    problems.clear();
    for (const Project& p : Project::list(KILN_PROJECTS_DIR, problems))
        for (const std::string& scene : p.scenes())
            CHECK(errorOf([&] { findGameType(p.game)->load(p.scene(scene), noFiles); }) == "");
    CHECK(problems.empty());
}

static void testManagingProjects(const std::string& folder) {
    namespace fs = std::filesystem;
    // Never the real trash.
    const std::string trash = folder + "/data/Trash", home = folder + "/projects";
    setenv("XDG_DATA_HOME", (folder + "/data").c_str(), 1);
    fs::create_directories(home);
    const std::string scene = "box 0 0 0\n";
    Project p = Project::create(home, "mine", "sandbox", scene);
    Project::create(home, "other", "sandbox", scene);

    const Project copy = p.copy(), second = p.copy();
    CHECK(copy.name == "mine-copy" && second.name == "mine-copy-2" && Project::load(copy.folder).name == "mine-copy");
    CHECK(readText(copy.scenePath("main")) == scene && fs::exists(p.folder));
    CHECK(!errorOf([&] { p.rename("other"); }).empty() && !errorOf([&] { p.rename("../x"); }).empty());
    CHECK(p.name == "mine" && fs::exists(home + "/mine"));
    p.rename("better");
    CHECK(!fs::exists(home + "/mine") && Project::load(home + "/better").name == "better");

    p.remove();
    CHECK(!fs::exists(home + "/better") && readText(trash + "/files/better/scenes/main.scene") == scene);
    const std::string info = readText(trash + "/info/better.trashinfo");
    CHECK(info.find("[Trash Info]\nPath=/") == 0 && info.find("/projects/better\nDeletionDate=20") != std::string::npos);
    CHECK(!errorOf([&] { p.remove(); }).empty());  // already gone
    Project again = Project::create(home, "better", "sandbox", scene);
    again.remove();  // does not replace the first one
    CHECK(fs::exists(trash + "/files/better") && fs::exists(trash + "/files/better-2"));
    std::vector<std::string> problems;
    CHECK(Project::list(home, problems).size() == 3 && problems.empty());  // the others are untouched

    // A folder that is a link: only the link goes.
    fs::create_directories(folder + "/elsewhere");
    Project far = Project::create(folder + "/elsewhere", "far", "sandbox", scene);
    fs::create_directory_symlink(fs::absolute(far.folder), home + "/link");
    Project::load(home + "/link").remove();
    CHECK(!fs::exists(fs::symlink_status(home + "/link")) && fs::exists(far.scenePath("main")));

    // Samples stay, a copy of one is an ordinary project.
    int samples = 0;
    for (const Project& q : Project::list(KILN_PROJECTS_DIR, problems)) {
        if (!q.sample) continue;
        ++samples;
        const std::string there = home + "/" + q.name;
        fs::copy(q.folder, there, fs::copy_options::recursive);
        Project s = Project::load(there);
        CHECK(!errorOf([&] { s.remove(); }).empty() && !errorOf([&] { s.rename("x"); }).empty() && fs::exists(there));
        s.save();
        CHECK(Project::load(there).sample);
        const Project own = s.copy();
        CHECK(!own.sample && !Project::load(own.folder).sample && own.scenes() == s.scenes());
        own.remove();
        CHECK(!fs::exists(own.folder));
    }
    CHECK(samples == 3);
}

/// Runs a few scripts without a window. Each entity is `kind x y z keys`.
struct ScriptRun {
    Level level;
    std::vector<std::string> printed, errors, drawn;
    std::set<std::string> held;
    std::string wentTo = "nowhere";
    std::unique_ptr<ScriptHost> host;

    ScriptRun(const std::string& scene, std::map<std::string, std::string> sources, PrefabSource prefabs = nullptr) {
        std::istringstream in(scene);
        level.populate(parseScene(in), noFiles);
        ScriptServices s;
        s.assets = &noFiles;
        s.load = [sources](const std::string& name) {
            if (!sources.contains(name)) throw std::runtime_error("no script " + name);
            return sources.at(name);
        };
        s.log = [this](const std::string& t, bool error) { (error ? errors : printed).push_back(t); };
        s.prefab = prefabs ? prefabs : [](const std::string& name) {
            if (name == "broken") return std::vector<EntityDesc>{{"box", {}, {}, "", "", 1}, {"nonsense", {}, {}, "", "", 2}};
            if (name != "enemy") throw std::runtime_error("no prefab " + name);
            std::istringstream text("box 0 1 0 name=body script=enemy\nsphere 1 2 0 name=eye\n");
            return parseScene(text);
        };
        s.held = s.pressed = [this](const std::string& k) { return held.contains(k); };
        s.text = [this](float, float, float, const std::string& t, Vec3) { drawn.push_back(t); };
        s.goTo = [this](const std::string& name) { wentTo = name; };
        host = std::make_unique<ScriptHost>(level, s);
    }
    void step(int count = 1) {
        while (count-- > 0) {
            level.rememberTransforms();
            host->update(1.0f / 120);
            level.physics.step(level.registry, 1.0f / 120);
            host->contacts();
        }
    }
    bool failedWith(const std::string& text) const {
        return errors.size() == 1 && errors[0].find(text) != std::string::npos;
    }
};

static void testScripts() {
    {   // own variables for each entity, a shared table, start before update
        ScriptRun run("empty 0 0 0 script=a\nempty 5 0 0 script=a\n",
                      {{"a", "local n = 0\nmine = self.x\nfunction start() game.sum = (game.sum or 0) + mine + 1 end\n"
                             "function update(dt) n = n + 1 if n == 3 then print(mine, game.sum) end end"}});
        run.step(3);
        CHECK(run.errors.empty() && run.printed.size() == 2);
        CHECK(run.printed[0] == "0.0  7.0" && run.printed[1] == "5.0  7.0");
    }
    {   // moving, spawning, touching, destroying
        ScriptRun run("box 0 -0.5 0 size=20,1,20 name=floor\nsphere 0 2 0 mass=2 name=ball script=ball\n",
                      {{"ball", "function start() coin = spawn('sphere', 2, 0.5, 0, {trigger=true, name='coin', color={1,0,0}}) end\n"
                                "function update() if self.grounded then self:push(0.2, 0, 0) end end\n"
                                "function touch(o, speed) print(o.name, speed > 1) if o.name == 'coin' then o:destroy()"
                                " print(coin.alive, find('coin')) end end"}});
        run.step(400);
        CHECK(run.errors.empty() && run.printed.size() == 3);
        CHECK(run.printed.at(0) == "floor  true" && run.printed.at(2) == "false  nil");
        CHECK(run.level.registry.count() == 2);
    }
    {   // prefabs: all of it appears, its scripts run, and a mistake leaves nothing behind
        ScriptRun run("empty 0 0 0 script=a\n",
                      {{"a", "function start()\n local e = spawn('prefab', 5, 0, 0, {prefab='enemy', rotation={0,90,0}, name='boss'})\n"
                             " print(e.name, e.x, e.y, math.floor(find('eye').z + 0.5))\n"
                             " print(pcall(spawn, 'prefab', 0, 0, 0, {prefab='broken'}))\n"
                             " print(pcall(spawn, 'prefab', 0, 0, 0, {prefab='no'}))\nend"},
                       {"enemy", "function update() if not said then said = true print('hello from ' .. self.name) end end"}});
        run.step(3);
        CHECK(run.errors.empty() && run.level.registry.count() == 3 && run.printed.size() == 4);
        if (run.printed.size() == 4) {
            CHECK(run.printed[0] == "boss  5.0  1.0  -1");
            CHECK(run.printed[1].find("unknown kind") != std::string::npos && run.printed[2].find("no prefab no") != std::string::npos);
            CHECK(run.printed[3] == "hello from boss");
        }
    }
    {   // turning and spinning, rotation in scenes and in spawn
        ScriptRun run("box 0 0 0 size=1,1,1 rotation=0,0,90 to=0,9,0 speed=0.001 script=a\nbox 5 0 0 script=b\n",
                      {{"a", "function start() self:spin(0, 90, 0) spawn('box', 9, 0, 0, {rotation={0,45,0}}) end"},
                       {"b", "function start() self:turn(30, 0, 0) end"}});
        Registry& r = run.level.registry;
        const Entity a = run.level.entities[0], b = run.level.entities[1];
        CHECK(near(rotate(r.get<Transform>(a).rotation, {1, 0, 0}), {0, 1, 0}));
        run.step(120);
        CHECK(run.errors.empty() && near(rotate(r.get<Transform>(a).rotation, {0, 0, 1}), {1, 0, 0}, 0.03f));
        CHECK(near(toDegrees(r.get<Transform>(b).rotation), {30, 0, 0}, 0.01f));
        int diagonal = 0;
        r.each<Transform>([&](Entity, Transform& t) { diagonal += near(toDegrees(t.rotation), {0, 45, 0}, 0.01f); });
        CHECK(diagonal == 1);
    }
    {   // input, text, scene changes
        ScriptRun run("empty 0 0 0 script=a\n",
                      {{"a", "function update() if key('w') then scene('two') end end function draw() text(0,0,1,'hi') end"}});
        run.step();
        CHECK(run.wentTo == "nowhere");
        run.held.insert("w");
        run.step();
        run.host->draw();
        CHECK(run.wentTo == "two" && run.drawn == std::vector<std::string>{"hi"} && run.errors.empty());
    }
    // Mistakes stop only the script that made them, and say where.
    const std::map<std::string, std::string> bad = {
        {"function update(", "a.lua:1"},
        {"\nfunction update() local x = nil + 1 end", "a.lua:2"},
        {"function update() while true do end end", "too long"},
        {"function update() while true do pcall(function() while true do end end) end end", "too long"},
        {"function update() local t = {} for i = 1, 1e9 do t[i] = ('x'):rep(1e6) .. i end end", "not enough memory"},
        {"function update() self.x = 0/0 end", "finite"},
        {"function update() text(0, 0, 1, 'x') end", "inside draw"},
        {"function update() self:push(1, 0, 0) end", "mass"},
        {"function update() burst(0, 0, 0, {color = 'red'}) end", "burst"},
        {"function update() self:spin(1, 0, 0) end", "spin"},
        {"function update() self:turn(0/0, 0, 0) end", "finite"},
        {"function update() spawn('nonsense', 0, 0, 0) end", "unknown kind"},
        {"function update() spawn('empty', 0, 0, 0, {script='a'}) end", "too many"},
        {"function update() self:destroy() print(self.x) end", "does not exist"},
        {"io.open('/etc/passwd')", "io"},
        {"load('return 1')", "load"},
        {"error({})", "table"},
    };
    for (const auto& [source, expected] : bad) {
        if (expected == "too many") continue;  // grows on purpose, checked below
        ScriptRun run("empty 0 0 0 script=a\nempty 0 0 0 script=b\n",
                      {{"a", source}, {"b", "function update() print('fine') end"}});
        run.step(2);
        if (!run.failedWith(expected)) std::printf("  wanted '%s', got '%s'\n", expected.c_str(), run.errors.empty() ? "" : run.errors[0].c_str());
        CHECK(run.failedWith(expected) && run.host->failures() == 1 && run.printed.size() == 2);
    }
    {   // a script that multiplies itself hits the limit instead of the memory
        ScriptRun run("empty 0 0 0 script=a\n", {{"a", "function update() spawn('empty', 0, 0, 0, {script='a'}) end"}});
        for (int i = 0; i < 16 && run.errors.empty(); ++i) run.step();
        CHECK(!run.errors.empty() && run.errors[0].find("too many") != std::string::npos);
        CHECK(run.level.registry.count() <= 5000);
    }
    {   // the sample game: standing still, the hunter or the clock wins
        const std::string folder = KILN_PROJECTS_DIR "/coins";
        Project p = Project::load(folder);
        std::map<std::string, std::string> sources;
        for (const std::string& name : p.scripts()) sources[name] = readText(p.scriptPath(name));
        ScriptRun run(readText(p.scenePath("main")), sources, [p](const std::string& name) { return p.prefab(name); });
        run.step(120 * 50);
        run.host->draw();
        CHECK(run.errors.empty());
        CHECK(std::find(run.drawn.begin(), run.drawn.end(), "PRESS R TO PLAY AGAIN") != run.drawn.end());
        // and a new project starts without errors
        const GameType* lua = findGameType("lua");
        auto starters = lua->starterScripts();
        ScriptRun fresh(lua->starterScene(), {starters.begin(), starters.end()});
        fresh.step(240);
        fresh.host->draw();
        CHECK(fresh.errors.empty() && fresh.printed.size() == 1);
    }
}

static void testParticles() {
    Particles p;
    Burst b;
    b.count = 200;
    b.life = 1;
    p.emit({1, 2, 3}, b);
    CHECK(p.all().size() == 200);
    Vec3 sum;
    for (const Particle& q : p.all()) {
        CHECK(q.position == (Vec3{1, 2, 3}) && length(q.velocity) <= b.speed + 1e-3f && length(q.velocity) >= b.speed * 0.49f);
        sum += normalize(q.velocity);
    }
    CHECK(length(sum) / 200 < 0.2f);  // all directions
    for (int i = 0; i < 60; ++i) p.update(1.0f / 120);
    CHECK(p.all().size() == 200 && p.all()[0].velocity.y < 1);  // none before 0.6 of a life, and they fall
    for (int i = 0; i < 61; ++i) p.update(1.0f / 120);
    CHECK(p.all().empty());
    b.spread = 0;
    b.direction = {5, 0, 0};
    p.emit({}, b);
    for (const Particle& q : p.all()) CHECK(near(normalize(q.velocity), {1, 0, 0}));
    b.count = 100000;
    p.emit({}, b);
    CHECK(p.all().size() == Particles::kMax);

    // An emitter sends them out at its rate, the way it is turned.
    Level level;
    std::istringstream in("emitter 0 1 0 rate=60 life=10 spread=0 gravity=0 rotation=0,0,-90 glow=1\n");
    level.populate(parseScene(in), noFiles);
    for (int i = 0; i < 120; ++i) level.moveParticles(1.0f / 120);
    CHECK(std::abs(int(level.particles.all().size()) - 60) <= 1);
    for (const Particle& q : level.particles.all()) CHECK(q.glow && q.velocity.x > 0.1f && near(q.position.y, 1));

    // From scripts, with dust that rises from a hit.
    ScriptRun run("empty 0 0 0 script=a\nemitter 0 0 0 rate=0 script=b\n",
                  {{"a", "function start() burst(1, 2, 3, {count = 5, color = {1, 0, 0}, glow = true}) burst(0, 0, 0) end"},
                   {"b", "function start() self.rate = 120 end"}});
    run.step();
    CHECK(run.errors.empty() && run.level.particles.all().size() == 21 && run.level.particles.all()[0].glow);
    CHECK(near(run.level.particles.all()[0].color, {1, 0, 0}) && !run.level.particles.all()[20].glow);
    for (int i = 0; i < 12; ++i) run.level.moveParticles(1.0f / 120);
    CHECK(run.level.particles.all().size() >= 32);

    Level drop;
    std::istringstream floor("box 0 -0.5 0 size=9,1,9\nsphere 2 1 0 mass=1\n");
    drop.populate(parseScene(floor), noFiles);
    drop.registry.get<RigidBody>(drop.entities[1]).velocity.y = -8;
    for (int i = 0; i < 30; ++i) {
        drop.physics.step(drop.registry, 1.0f / 120);
        drop.raiseDust();
    }
    CHECK(!drop.particles.all().empty() && near(drop.particles.all()[0].position, {2, 0, 0}, 0.1f));
}

static void testSound() {
    auto flat = std::make_shared<Sound>();
    flat->samples.assign(100, 0.1f);
    Mixer mixer;
    float out[80];
    mixer.play(flat, 1);
    mixer.play(flat, 2, 2);  // twice as loud, over in half the time
    mixer.mix(out, 80);
    CHECK(near(out[10], std::tanh(0.3f)) && near(out[70], std::tanh(0.1f)) && mixer.playing() == 1);
    mixer.mix(out, 80);
    CHECK(near(out[10], std::tanh(0.1f)) && out[30] == 0 && mixer.playing() == 0);
    for (int i = 0; i < 100; ++i) mixer.play(flat, 4);
    CHECK(mixer.playing() == Mixer::kMaxVoices);
    mixer.mix(out, 80);
    for (float v : out) CHECK(std::fabs(v) <= 1);
    mixer.play(flat, 1, NAN);
    mixer.play(nullptr);
    mixer.volume = 0;
    mixer.mix(out, 10);
    CHECK(out[5] == 0);
    // Every sound of the samples loads and can be heard, but does not clip.
    int files = 0;
    for (const auto& f : std::filesystem::recursive_directory_iterator(KILN_PROJECTS_DIR)) {
        if (f.path().extension() != ".wav") continue;
        ++files;
        float peak = 0;
        const auto sound = Audio::loadWav(f.path().string());  // has to outlive the loop
        for (float v : sound->samples) peak = std::max(peak, std::fabs(v));
        CHECK(peak > 0.1f && peak < 1);
    }
    CHECK(files > 5 && !errorOf([] { Audio::loadWav("/nothing.wav"); }).empty());
}

static void testSandbox() {
    // The wall and the tower of the sample stand still until something hits them.
    const auto scene = Project::load(KILN_PROJECTS_DIR "/sandbox").scene("blocks");
    Level level;
    level.populate(scene, noFiles);
    Registry& r = level.registry;
    std::vector<Entity> boxes;
    std::vector<Vec3> start;
    for (size_t i = 0; i < scene.size(); ++i)
        if (scene[i].kind == "box" && scene[i].has("mass") && scene[i].position.z < 0) {
            boxes.push_back(level.entities[i]);
            start.push_back(scene[i].position);
        }
    auto run = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            level.moveMovers(1.0f / 120);
            level.physics.step(r, 1.0f / 120);
        }
    };
    run(3600);
    float worst = 0;
    for (size_t i = 0; i < boxes.size(); ++i) {
        worst = std::max(worst, length(r.get<Transform>(boxes[i]).position - start[i]));
        CHECK(tilt(r, boxes[i]) < 0.5f);
    }
    std::printf("sandbox: %zu boxes, moved %.3f at most in 30 s\n", boxes.size(), double(worst));
    CHECK(boxes.size() > 30 && worst < 0.03f);

    // Three heavy balls bring the wall down, the fourth one takes the tower.
    for (float x : {-2.0f, 0.0f, 2.0f, 5.5f}) {
        Entity ball = addBody(r, {x, 2.5f, 6}, Collider::sphere(0.35f), true);
        r.get<RigidBody>(ball).velocity = {0, x > 5 ? 4.0f : 2.0f, -18};
        r.get<RigidBody>(ball).inverseMass = 0.25f;
    }
    run(1800);
    int fell = 0, turned = 0;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const Transform& t = r.get<Transform>(boxes[i]);
        fell += start[i].y - t.position.y > 0.4f;
        turned += rotate(t.rotation, {0, 1, 0}).y < 0.7f;
        CHECK(t.position.y > 0.2f || t.position.y < -3);  // none is stuck in the floor
        if (t.position.y > 0) CHECK(length(r.get<RigidBody>(boxes[i]).velocity) < 0.05f);
    }
    std::printf("sandbox: after four balls %d boxes fell, %d of them on another side\n", fell, turned);
    CHECK(fell >= 20 && turned >= 10);
}

static void testLevels() {
    for (int level = 1; level <= 3; ++level) {
        auto scene = loadScene(KILN_PROJECTS_DIR "/marble/scenes/level" + std::to_string(level) + ".scene");
        World world(scene, noFiles);
        Bot bot;
        std::map<std::string, int> heard;
        while (!world.won && world.time < 120) {
            world.step(bot.think(world), 1.0f / 120);
            for (const World::Noise& n : world.noises) ++heard[n.sound];
        }
        CHECK(heard["coin"] == world.gemsTotal && heard["win"] == 1 && heard["lose"] == world.falls);
        Vec3 p = world.registry.get<Transform>(world.player).position;
        std::printf("level %d: %s in %.1f s, %d falls, %d gems left, ball at %.1f %.1f %.1f\n", level,
                    world.won ? "won" : "NOT won", double(world.time), world.falls, world.gemsLeft, double(p.x),
                    double(p.y), double(p.z));
        CHECK(world.won);
    }
}

int main() {
    testMath();
    testEcs();
    testPhysics();
    testRotation();
    testFiles();
    testInput();
    testRoundTrip();
    testTextures();
    testScripts();
    testParticles();
    testSound();
    const auto folder = std::filesystem::temp_directory_path() / ("kiln-tests-" + std::to_string(SDL_GetTicksNS()) +
                                                                  "-" + std::to_string(SDL_GetCurrentThreadID()));
    std::filesystem::create_directories(folder);
    testDocument(folder.string());
    testProjects(folder.string());
    testGroups(folder.string());
    std::filesystem::create_directories(folder.string() + "/prefabs");
    testPrefabs(folder.string() + "/prefabs");
    testManagingProjects(folder.string() + "/managing");
    std::filesystem::remove_all(folder);
    testSandbox();
    testLevels();
    std::puts(failures ? "FAILED" : "all tests passed");
    return failures != 0;
}
