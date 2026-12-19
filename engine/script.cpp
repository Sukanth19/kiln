#include "script.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>
// Lua is compiled as c++ (see CMakeLists.txt), so its errors are exceptions
// and destructors in the functions below always run.
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

namespace kiln {
namespace {
constexpr int kMaxInstructions = 5'000'000;        // per call, then it counts as stuck
constexpr size_t kMaxMemory = 64u * 1024u * 1024u;  // for all scripts together
constexpr size_t kMaxEntities = 5000;               // spawn stops working after that
constexpr const char* kEntityType = "kiln.entity";
}  // namespace

struct ScriptHost::Impl {
    struct Script {
        Entity entity;
        std::string name;
        int environment = LUA_NOREF;
        bool started = false, failed = false;
    };

    Level& level;
    ScriptServices services;
    lua_State* L = nullptr;
    size_t memory = 0;
    std::vector<Script> scripts;
    std::set<std::pair<uint32_t, uint32_t>> touching;
    int failed = 0;
    float time = 0;
    bool drawing = false;

    Impl(Level& l, ScriptServices s) : level(l), services(std::move(s)) {}
    ~Impl() {
        if (L) lua_close(L);
    }

    static Impl& of(lua_State* state) { return **static_cast<Impl**>(lua_getextraspace(state)); }

    static void* allocate(void* self, void* block, size_t before, size_t after) {
        Impl& host = *static_cast<Impl*>(self);
        if (!block) before = 0;  // lua passes a type tag then
        if (after == 0) {
            std::free(block);
            host.memory -= before;
            return nullptr;
        }
        if (after > before && host.memory + after - before > kMaxMemory) return nullptr;
        void* fresh = std::realloc(block, after);
        if (fresh) host.memory += after - before;
        return fresh;
    }

    static void stuck(lua_State* state, lua_Debug*) {
        // From here every instruction fails, so a pcall cannot keep it alive.
        lua_sethook(state, stuck, LUA_MASKCOUNT, 1);
        luaL_error(state, "took too long, is there an endless loop?");
    }

    void log(const std::string& text, bool error) {
        if (services.log) services.log(text, error);
    }

    // ---- values ----

    static void pushEntity(lua_State* state, Entity e) {
        new (lua_newuserdatauv(state, sizeof(Entity), 0)) Entity(e);
        luaL_setmetatable(state, kEntityType);
    }
    static Entity& rawEntity(lua_State* state, int at) {
        return *static_cast<Entity*>(luaL_checkudata(state, at, kEntityType));
    }
    static Entity liveEntity(lua_State* state, int at) {
        Entity e = rawEntity(state, at);
        if (!of(state).level.registry.alive(e)) luaL_error(state, "this entity does not exist any more");
        return e;
    }
    static float number(lua_State* state, int at) { return float(luaL_checknumber(state, at)); }
    static float number(lua_State* state, int at, float fallback) {
        return float(luaL_optnumber(state, at, lua_Number(fallback)));
    }

    /// The float behind a property such as x or vy. Null if there is none.
    static float* property(Registry& r, Entity e, const std::string& key) {
        if (key.size() == 1 && key[0] >= 'x' && key[0] <= 'z')
            return &r.get<Transform>(e).position[key[0] - 'x'];
        RigidBody* body = r.tryGet<RigidBody>(e);
        if (body && key.size() == 2 && key[0] == 'v' && key[1] >= 'x' && key[1] <= 'z')
            return &body->velocity[key[1] - 'x'];
        if (MeshRenderer* m = r.tryGet<MeshRenderer>(e); m && key == "glow") return &m->material.emissive;
        if (Emitter* emitter = r.tryGet<Emitter>(e); emitter && key == "rate") return &emitter->rate;
        return nullptr;
    }

    // ---- entity ----

    static int entityIndex(lua_State* state) {
        Impl& host = of(state);
        Entity e = rawEntity(state, 1);
        const std::string key = luaL_checkstring(state, 2);
        if (key == "alive") return lua_pushboolean(state, host.level.registry.alive(e)), 1;
        if (luaL_getmetafield(state, 1, key.c_str()) == LUA_TFUNCTION && key.substr(0, 2) != "__") return 1;
        e = liveEntity(state, 1);
        if (key == "name" || key == "kind") {
            const Tag* tag = host.level.registry.tryGet<Tag>(e);
            const std::string& text = key == "name" ? tag->name : tag->kind;
            return lua_pushlstring(state, text.data(), text.size()), 1;
        }
        if (key == "grounded") return lua_pushboolean(state, host.grounded(e)), 1;
        if (float* v = property(host.level.registry, e, key)) return lua_pushnumber(state, lua_Number(*v)), 1;
        // Something that cannot move has no speed, which is not a mistake.
        if (key == "vx" || key == "vy" || key == "vz") return lua_pushnumber(state, 0), 1;
        return luaL_error(state, "an entity has no '%s'", key.c_str());
    }

    static int entityNewIndex(lua_State* state) {
        Entity e = liveEntity(state, 1);
        const std::string key = luaL_checkstring(state, 2);
        float value = number(state, 3);
        if (!std::isfinite(value)) return luaL_error(state, "%s has to be a finite number", key.c_str());
        float* v = property(of(state).level.registry, e, key);
        if (!v) return luaL_error(state, "cannot set '%s' on this entity", key.c_str());
        *v = value;
        return 0;
    }

    static int entityEquals(lua_State* state) {
        return lua_pushboolean(state, rawEntity(state, 1) == rawEntity(state, 2)), 1;
    }

    static int entityDestroy(lua_State* state) {
        of(state).level.registry.destroy(rawEntity(state, 1));
        return 0;
    }

    static int entityPush(lua_State* state) {
        Entity e = liveEntity(state, 1);
        RigidBody* body = of(state).level.registry.tryGet<RigidBody>(e);
        if (!body || body->inverseMass == 0) return luaL_error(state, "only things with mass can be pushed");
        body->velocity += Vec3{number(state, 2), number(state, 3), number(state, 4)} * body->inverseMass;
        return 0;
    }

    static int entityColor(lua_State* state) {
        Entity e = liveEntity(state, 1);
        Vec3 color{number(state, 2), number(state, 3), number(state, 4)};
        Registry& r = of(state).level.registry;
        if (MeshRenderer* m = r.tryGet<MeshRenderer>(e)) m->material.color = color;
        if (PointLight* light = r.tryGet<PointLight>(e)) light->color = color;
        return 0;
    }

    /// Moves without the trail of blending between two steps.
    static int entityTeleport(lua_State* state) {
        Entity e = liveEntity(state, 1);
        Registry& r = of(state).level.registry;
        r.get<Transform>(e).teleport({number(state, 2), number(state, 3), number(state, 4)});
        if (RigidBody* body = r.tryGet<RigidBody>(e)) body->velocity = body->angularVelocity = {};
        return 0;
    }

    /// turn(x, y, z): faces this way, in degrees like the rotation in a scene.
    static int entityTurn(lua_State* state) {
        Entity e = liveEntity(state, 1);
        const Vec3 degrees{number(state, 2), number(state, 3), number(state, 4)};
        if (!std::isfinite(length(degrees))) return luaL_error(state, "a rotation needs finite numbers");
        of(state).level.registry.get<Transform>(e).rotation = fromDegrees(degrees);
        return 0;
    }

    /// spin(x, y, z): keeps turning, in degrees per second.
    static int entitySpin(lua_State* state) {
        Entity e = liveEntity(state, 1);
        const Vec3 speed = Vec3{number(state, 2), number(state, 3), number(state, 4)} * (kPi / 180);
        if (!std::isfinite(length(speed))) return luaL_error(state, "a spin needs finite numbers");
        RigidBody* body = of(state).level.registry.tryGet<RigidBody>(e);
        if (!body) return luaL_error(state, "only things with mass or a 'to' can spin");
        body->angularVelocity = speed;
        return 0;
    }

    bool grounded(Entity e) const {
        for (const Contact& c : level.physics.contacts()) {
            if (c.trigger) continue;
            if ((c.a == e && c.normal.y < -0.6f) || (c.b == e && c.normal.y > 0.6f)) return true;
        }
        return false;
    }

    // ---- globals ----

    static int find(lua_State* state) {
        const std::string name = luaL_checkstring(state, 1);
        Entity found;
        of(state).level.registry.each<Tag>([&](Entity e, Tag& tag) {
            if (tag.name == name) found = e;
        });
        if (of(state).level.registry.alive(found)) pushEntity(state, found);
        else lua_pushnil(state);
        return 1;
    }

    static int findAll(lua_State* state) {
        const std::string name = luaL_checkstring(state, 1);
        std::vector<Entity> found;
        of(state).level.registry.each<Tag>([&](Entity e, Tag& tag) {
            if (tag.name == name) found.push_back(e);
        });
        lua_createtable(state, int(found.size()), 0);
        // Pools are walked backwards, so this gives scene order.
        for (size_t i = 0; i < found.size(); ++i) {
            pushEntity(state, found[found.size() - 1 - i]);
            lua_rawseti(state, -2, lua_Integer(i + 1));
        }
        return 1;
    }

    /// Reads {key = value} into a description. Lists of three numbers are vectors.
    static void readKeys(lua_State* state, int table, EntityDesc& d) {
        if (lua_isnoneornil(state, table)) return;
        luaL_checktype(state, table, LUA_TTABLE);
        lua_pushnil(state);
        while (lua_next(state, table)) {
            if (lua_type(state, -2) != LUA_TSTRING) luaL_error(state, "the keys have to be names");
            std::string key = lua_tostring(state, -2), value;
            if (lua_istable(state, -1)) {
                for (int i = 1; i <= 3; ++i) {
                    lua_rawgeti(state, -1, i);
                    if (!lua_isnumber(state, -1)) luaL_error(state, "%s needs three numbers", key.c_str());
                    value += (i > 1 ? "," : "") + formatNumber(float(lua_tonumber(state, -1)));
                    lua_pop(state, 1);
                }
            } else if (lua_isboolean(state, -1)) {
                value = lua_toboolean(state, -1) ? "1" : "";
            } else {
                value = luaL_checkstring(state, -1);
            }
            if (!value.empty()) d.set(key, value);
            lua_pop(state, 1);
        }
    }

    /// spawn(kind, x, y, z, {key = value})
    static int spawn(lua_State* state) {
        Impl& host = of(state);
        if (host.level.registry.count() >= kMaxEntities) return luaL_error(state, "too many entities");
        EntityDesc d;
        d.kind = luaL_checkstring(state, 1);
        d.position = {number(state, 2), number(state, 3), number(state, 4)};
        readKeys(state, 5, d);
        std::string problem;
        Entity e;  // the first one, for a prefab
        std::vector<Entity> made;
        try {
            const PrefabSource none = [](const std::string&) -> std::vector<EntityDesc> {
                throw std::runtime_error("there are no prefabs here");
            };
            const std::vector<EntityDesc> all = expand({d}, host.services.prefab ? host.services.prefab : none).entities;
            if (all.empty()) throw std::runtime_error("the prefab is empty");
            if (host.level.registry.count() + all.size() > kMaxEntities) throw std::runtime_error("too many entities");
            try {
                for (const EntityDesc& one : all) made.push_back(host.level.add(one, *host.services.assets));
            } catch (...) {  // all of it or nothing
                for (Entity half : made) host.level.registry.destroy(half);
                throw;
            }
            e = made[0];
            for (Entity one : made)
                if (host.level.registry.alive(one) && !host.attach(one)) problem = "its script failed";
        } catch (const std::runtime_error& error) {
            problem = error.what();
        }
        if (!problem.empty()) return luaL_error(state, "cannot spawn %s: %s", d.kind.c_str(), problem.c_str());
        pushEntity(state, e);
        return 1;
    }

    /// burst(x, y, z, {key = value}): a puff of particles.
    static int burst(lua_State* state) {
        const Vec3 at{number(state, 1), number(state, 2), number(state, 3)};
        EntityDesc d;
        readKeys(state, 4, d);
        std::string problem;
        try {
            of(state).level.particles.emit(at, Level::burstFrom(d));
        } catch (const std::runtime_error& error) {
            problem = error.what();
        }
        if (!problem.empty()) return luaL_error(state, "burst: %s", problem.c_str());
        return 0;
    }

    static int distance(lua_State* state) {
        Registry& r = of(state).level.registry;
        Vec3 a = r.get<Transform>(liveEntity(state, 1)).position, b = r.get<Transform>(liveEntity(state, 2)).position;
        return lua_pushnumber(state, lua_Number(length(a - b))), 1;
    }

    static int key(lua_State* state) {
        Impl& host = of(state);
        return lua_pushboolean(state, host.services.held && host.services.held(luaL_checkstring(state, 1))), 1;
    }
    static int pressed(lua_State* state) {
        Impl& host = of(state);
        return lua_pushboolean(state, host.services.pressed && host.services.pressed(luaL_checkstring(state, 1))), 1;
    }
    static int mouse(lua_State* state) {
        Impl& host = of(state);
        Vec3 m = host.services.mouse ? host.services.mouse() : Vec3{};
        lua_pushnumber(state, lua_Number(m.x));
        lua_pushnumber(state, lua_Number(m.y));
        return 2;
    }
    static int camera(lua_State* state) {
        Impl& host = of(state);
        Vec3 eye{number(state, 1), number(state, 2), number(state, 3)};
        Vec3 target{number(state, 4), number(state, 5), number(state, 6)};
        if (host.services.camera) host.services.camera(eye, target);
        return 0;
    }
    /// text(x, y, size, string, r, g, b): x and y go from 0 to 1.
    static int text(lua_State* state) {
        Impl& host = of(state);
        if (!host.drawing) return luaL_error(state, "text only works inside draw()");
        Vec3 color{number(state, 5, 1), number(state, 6, 1), number(state, 7, 1)};
        const char* s = luaL_checkstring(state, 4);
        if (host.services.text) host.services.text(number(state, 1), number(state, 2), number(state, 3), s, color);
        return 0;
    }
    static int sound(lua_State* state) {
        Impl& host = of(state);
        const char* name = luaL_checkstring(state, 1);
        if (host.services.sound) host.services.sound(name, number(state, 2, 1), number(state, 3, 1));
        return 0;
    }
    static int scene(lua_State* state) {
        Impl& host = of(state);
        if (host.services.goTo) host.services.goTo(luaL_checkstring(state, 1));
        return 0;
    }
    static int restart(lua_State* state) {
        Impl& host = of(state);
        if (host.services.goTo) host.services.goTo("");
        return 0;
    }
    static int now(lua_State* state) { return lua_pushnumber(state, lua_Number(of(state).time)), 1; }
    static int print(lua_State* state) {
        std::string line;
        for (int i = 1, n = lua_gettop(state); i <= n; ++i) {
            size_t size = 0;
            const char* s = luaL_tolstring(state, i, &size);
            line += (i > 1 ? "  " : "") + std::string(s, size);
            lua_pop(state, 1);
        }
        of(state).log(line, false);
        return 0;
    }

    // ---- running ----

    /// Builds the lua state. Runs protected, so it may throw lua errors.
    static int setup(lua_State* state) {
        const luaL_Reg libraries[] = {{LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table},
                                      {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math},
                                      {LUA_UTF8LIBNAME, luaopen_utf8}};
        for (const luaL_Reg& l : libraries) {
            luaL_requiref(state, l.name, l.func, 1);
            lua_pop(state, 1);
        }
        // Projects can come from anyone, so scripts get no files, and no
        // bytecode, which could crash lua.
        for (const char* name : {"dofile", "loadfile", "load", "collectgarbage"}) {
            lua_pushnil(state);
            lua_setglobal(state, name);
        }
        const luaL_Reg globals[] = {{"find", find}, {"find_all", findAll}, {"spawn", spawn}, {"burst", burst}, {"distance", distance},
                                    {"key", key}, {"pressed", pressed}, {"mouse", mouse}, {"camera", camera},
                                    {"text", text}, {"sound", sound}, {"scene", scene}, {"restart", restart},
                                    {"time", now}, {"print", print}};
        for (const luaL_Reg& g : globals) lua_register(state, g.name, g.func);
        lua_newtable(state);  // shared between all scripts of the level
        lua_setglobal(state, "game");

        luaL_newmetatable(state, kEntityType);
        const luaL_Reg methods[] = {{"__index", entityIndex}, {"__newindex", entityNewIndex}, {"__eq", entityEquals},
                                    {"destroy", entityDestroy}, {"push", entityPush}, {"color", entityColor},
                                    {"teleport", entityTeleport}, {"turn", entityTurn}, {"spin", entitySpin},
                                    {nullptr, nullptr}};
        luaL_setfuncs(state, methods, 0);
        lua_pushliteral(state, "entity");
        lua_setfield(state, -2, "__metatable");  // hides it from getmetatable
        return 0;
    }

    static int traceback(lua_State* state) {
        // Messages already start with script:line.
        if (!lua_isstring(state, 1)) luaL_tolstring(state, 1, nullptr);
        return 1;
    }

    /// Calls what is on the stack. Logs errors and returns false for them.
    bool call(int arguments, std::string& problem) {
        int handler = lua_gettop(L) - arguments;
        lua_pushcfunction(L, traceback);
        lua_insert(L, handler);
        // A nested call, from spawn, shares the budget of the outer one.
        const bool outer = lua_gethook(L) == nullptr;
        if (outer) lua_sethook(L, stuck, LUA_MASKCOUNT, kMaxInstructions);
        int status = lua_pcall(L, arguments, 0, handler);
        if (outer) lua_sethook(L, nullptr, 0, 0);
        if (status != LUA_OK) {
            const char* s = lua_tostring(L, -1);
            problem = s ? s : "unknown error";
            lua_pop(L, 1);
        }
        lua_remove(L, handler);
        return status == LUA_OK;
    }

    void fail(size_t index, const std::string& problem) {
        scripts[index].failed = true;
        ++failed;
        log(problem + "  (script stopped)", true);
    }

    /// Loads the script of an entity, if it has one. False if that failed.
    bool attach(Entity e) {
        const Tag* tag = level.registry.tryGet<Tag>(e);
        if (!tag || tag->script.empty()) return true;
        scripts.push_back({e, tag->script, LUA_NOREF, false, false});
        const size_t index = scripts.size() - 1;
        const std::string name = tag->script;
        std::string source, problem;
        try {
            if (!services.load) throw std::runtime_error("scripts cannot be loaded here");
            source = services.load(name);
        } catch (const std::exception& error) {
            fail(index, error.what());
            return false;
        }
        luaL_checkstack(L, 8, "attach");
        if (luaL_loadbufferx(L, source.data(), source.size(), ("=" + name + ".lua").c_str(), "t") != LUA_OK) {
            problem = lua_tostring(L, -1);
            lua_pop(L, 1);
            fail(index, problem);
            return false;
        }
        // Its own globals, which fall back to the common ones.
        lua_newtable(L);
        pushEntity(L, e);
        lua_setfield(L, -2, "self");
        lua_newtable(L);
        lua_pushglobaltable(L);
        lua_setfield(L, -2, "__index");
        lua_setmetatable(L, -2);
        lua_pushvalue(L, -1);
        scripts[index].environment = luaL_ref(L, LUA_REGISTRYINDEX);
        lua_setupvalue(L, -2, 1);  // the first upvalue of a chunk is _ENV
        if (!call(0, problem)) {
            fail(index, problem);
            return false;
        }
        return true;
    }

    /// Calls a function of a script if it has one. `push` adds the arguments.
    template <class Push>
    void invoke(size_t index, const char* function, int arguments, Push&& push) {
        const Script s = scripts[index];
        if (s.failed || !level.registry.alive(s.entity)) return;
        lua_rawgeti(L, LUA_REGISTRYINDEX, s.environment);
        lua_pushstring(L, function);
        lua_rawget(L, -2);
        lua_remove(L, -2);
        if (!lua_isfunction(L, -1)) {
            lua_pop(L, 1);
            return;
        }
        push();
        std::string problem;
        if (!call(arguments, problem)) fail(index, problem);
    }
};

ScriptHost::ScriptHost(Level& level, ScriptServices services)
    : impl_(std::make_unique<Impl>(level, std::move(services))) {
    Impl& h = *impl_;
    h.L = lua_newstate(Impl::allocate, &h);
    if (!h.L) throw std::runtime_error("cannot start lua");
    *static_cast<Impl**>(lua_getextraspace(h.L)) = &h;
    lua_pushcfunction(h.L, Impl::setup);
    if (lua_pcall(h.L, 0, 0, 0) != LUA_OK) throw std::runtime_error("cannot set up lua");
    const std::vector<Entity> entities = level.entities;  // scripts may spawn more
    for (Entity e : entities) h.attach(e);
}

ScriptHost::~ScriptHost() = default;

void ScriptHost::update(float dt) {
    Impl& h = *impl_;
    h.time += dt;
    // Scripts spawned in here get their turn in the next step.
    const size_t count = h.scripts.size();
    for (size_t i = 0; i < count; ++i) {
        if (!h.scripts[i].started) {
            h.scripts[i].started = true;
            h.invoke(i, "start", 0, [] {});
        }
        h.invoke(i, "update", 1, [&] { lua_pushnumber(h.L, lua_Number(dt)); });
    }
    std::erase_if(h.scripts, [&](const Impl::Script& s) {
        if (h.level.registry.alive(s.entity)) return false;
        luaL_unref(h.L, LUA_REGISTRYINDEX, s.environment);
        return true;
    });
}

void ScriptHost::contacts() {
    Impl& h = *impl_;
    const std::vector<Contact> now = h.level.physics.contacts();
    std::set<std::pair<uint32_t, uint32_t>> current;
    const size_t count = h.scripts.size();
    for (const Contact& c : now) {
        auto pair = std::minmax(c.a.index, c.b.index);
        current.insert(pair);
        if (h.touching.contains(pair)) continue;
        for (size_t i = 0; i < count; ++i) {
            const Entity e = h.scripts[i].entity;
            if (!(e == c.a) && !(e == c.b)) continue;
            const Entity other = e == c.a ? c.b : c.a;
            if (!h.level.registry.alive(other)) continue;
            h.invoke(i, "touch", 2, [&] {
                Impl::pushEntity(h.L, other);
                lua_pushnumber(h.L, lua_Number(c.speed));
            });
        }
    }
    h.touching = std::move(current);
}

void ScriptHost::draw() {
    Impl& h = *impl_;
    h.drawing = true;
    const size_t count = h.scripts.size();
    for (size_t i = 0; i < count; ++i) h.invoke(i, "draw", 0, [] {});
    h.drawing = false;
}

int ScriptHost::failures() const { return impl_->failed; }

}  // namespace kiln
