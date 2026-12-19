#include "game_type.h"
#include "marble/play_scene.h"
#include "sandbox/sandbox_scene.h"
#include "script/script_scene.h"

using namespace kiln;

namespace {

class Sandbox : public GameType {
public:
    std::string id() const override { return "sandbox"; }
    std::string description() const override { return "no rules, just physics: fly around and throw things"; }
    std::unique_ptr<Level> load(const std::vector<EntityDesc>& scene, const MeshLookup& mesh) const override {
        auto level = std::make_unique<Level>();
        level->populate(scene, mesh);
        return level;
    }
    void start(Stage& stage, const std::string& scene, bool) const override {
        Input& in = stage.input;
        in.bind("forward", {SDL_SCANCODE_W, SDL_SCANCODE_UP});
        in.bind("back_up", {SDL_SCANCODE_S, SDL_SCANCODE_DOWN});
        in.bind("left", {SDL_SCANCODE_A, SDL_SCANCODE_LEFT});
        in.bind("right", {SDL_SCANCODE_D, SDL_SCANCODE_RIGHT});
        in.bind("down", {SDL_SCANCODE_Q});
        in.bind("up", {SDL_SCANCODE_E});
        in.bind("throw", {SDL_SCANCODE_SPACE, SDL_SCANCODE_F});
        in.bind("restart", {SDL_SCANCODE_R});
        in.bind("back", {SDL_SCANCODE_ESCAPE});
        stage.setScene(std::make_unique<SandboxScene>(scene));
    }
    std::string starterScene() const override {
        return "# a floor, some boxes to knock over and a light\n"
               "camera 7 4 9 look=0,1,0\n"
               "box 0 -0.5 0 size=20,1,20\n"
               "box -0.6 0.5 0 mass=1 color=0.8,0.5,0.25\n"
               "box 0.6 0.5 0 mass=1 color=0.8,0.5,0.25\n"
               "box 0 1.5 0 mass=1 color=0.85,0.6,0.3\n"
               "sphere 3 2 1 mass=1 bounce=0.6 color=0.9,0.3,0.2\n"
               "light -3 3 3\n";
    }
};

class Script : public GameType {
public:
    std::string id() const override { return "lua"; }
    std::string description() const override { return "your own rules, written in lua inside the editor"; }
    bool runsScripts() const override { return true; }
    std::unique_ptr<Level> load(const std::vector<EntityDesc>& scene, const MeshLookup& mesh) const override {
        auto level = std::make_unique<Level>();
        level->populate(scene, mesh);
        return level;
    }
    void start(Stage& stage, const std::string& scene, bool) const override {
        stage.input.bind("back", {SDL_SCANCODE_ESCAPE});
        stage.setScene(std::make_unique<ScriptScene>(scene));
    }
    std::string starterScene() const override {
        return "# the ball is moved by scripts/player.lua\n"
               "camera 0 6 10 look=0,0,0\n"
               "box 0 -0.5 0 size=16,1,16\n"
               "sphere 0 1 0 mass=1 color=0.95,0.4,0.15 name=player script=player\n"
               "box 4 0.5 -3 mass=0.5 color=0.8,0.5,0.25\n"
               "light -3 3 2\n";
    }
    std::vector<std::pair<std::string, std::string>> starterScripts() const override {
        return {{"player", R"(-- moves the ball. see docs/scripting.md for everything scripts can do

local push = 14
local jump = 7

function start()
  print("hello from " .. self.name)
end

function update(dt)
  if key("a") then self.vx = self.vx - push * dt end
  if key("d") then self.vx = self.vx + push * dt end
  if key("w") then self.vz = self.vz - push * dt end
  if key("s") then self.vz = self.vz + push * dt end
  if pressed("space") and self.grounded then self.vy = jump end
  if self.y < -8 then self:teleport(0, 2, 0) end

  camera(self.x, self.y + 5, self.z + 9,  self.x, self.y, self.z)
end

function draw()
  text(0.5, 0.95, 1, "WASD ROLL   SPACE JUMP")
end
)"}};
    }
};

class Marble : public GameType {
public:
    std::string id() const override { return "marble"; }
    std::string description() const override { return "roll a ball, collect the gems, reach the goal"; }
    std::vector<Kind> kinds() const override { return World::kinds(); }
    std::unique_ptr<Level> load(const std::vector<EntityDesc>& scene, const MeshLookup& mesh) const override {
        return std::make_unique<World>(scene, mesh);
    }
    void start(Stage& stage, const std::string& scene, bool bot) const override {
        bind(stage.input);
        stage.setScene(std::make_unique<PlayScene>(scene, bot, false));
    }
    void startTitle(Stage& stage, const std::string&) const override {
        bind(stage.input);
        stage.setScene(std::make_unique<PlayScene>(stage.scenes.front(), true, true));
    }
    std::string starterScene() const override {
        return "# roll to the gem, then to the goal\n"
               "player 0 1 0\n"
               "platform 0 -0.5 -5 size=8,1,16\n"
               "gem 0 0.7 -6\n"
               "goal 0 0.05 -11\n"
               "waypoint 0 0 -11\n";
    }

private:
    static void bind(Input& in) {
        in.bind("forward", {SDL_SCANCODE_W});
        in.bind("back_up", {SDL_SCANCODE_S});
        in.bind("left", {SDL_SCANCODE_A});
        in.bind("right", {SDL_SCANCODE_D});
        in.bind("jump", {SDL_SCANCODE_SPACE});
        in.bind("look_left", {SDL_SCANCODE_LEFT, SDL_SCANCODE_Q});
        in.bind("look_right", {SDL_SCANCODE_RIGHT, SDL_SCANCODE_E});
        in.bind("look_up", {SDL_SCANCODE_UP});
        in.bind("look_down", {SDL_SCANCODE_DOWN});
        in.bind("start", {SDL_SCANCODE_RETURN, SDL_SCANCODE_SPACE});
        in.bind("restart", {SDL_SCANCODE_R});
        in.bind("back", {SDL_SCANCODE_ESCAPE});
        in.bind("stats", {SDL_SCANCODE_F3});
    }
};

}  // namespace

const std::vector<std::unique_ptr<GameType>>& gameTypes() {
    static const auto types = [] {
        std::vector<std::unique_ptr<GameType>> list;
        list.push_back(std::make_unique<Script>());
        list.push_back(std::make_unique<Sandbox>());
        list.push_back(std::make_unique<Marble>());
        return list;
    }();
    return types;
}

const GameType* findGameType(const std::string& id) {
    for (const auto& t : gameTypes())
        if (t->id() == id) return t.get();
    return nullptr;
}
