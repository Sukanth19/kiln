#include "editor.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

using namespace kiln;

std::vector<Editor::LogLine>& editorLog() {
    static std::vector<Editor::LogLine> lines;
    return lines;
}

namespace {

void SDLCALL logToConsole(void*, int, SDL_LogPriority priority, const char* message) {
    auto& lines = editorLog();
    if (lines.size() > 1000) lines.erase(lines.begin(), lines.begin() + 500);
    lines.push_back({priority >= SDL_LOG_PRIORITY_WARN, message});
    std::fprintf(stderr, "%s\n", message);
}

void applyStyle(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    ImGui::StyleColorsDark(&s);
    s.WindowRounding = s.ChildRounding = s.PopupRounding = 8;
    s.FrameRounding = s.GrabRounding = s.TabRounding = 5;
    s.WindowPadding = {12, 12};
    s.FramePadding = {9, 5};
    s.ItemSpacing = {8, 7};
    s.ScrollbarSize = 11;
    s.WindowBorderSize = s.PopupBorderSize = 1;
    s.TabBarOverlineSize = 2;
    s.WindowMenuButtonPosition = ImGuiDir_None;
    s.DockingSeparatorSize = 3;

    auto set = [&](ImGuiCol slot, float r, float g, float b, float a = 1) { s.Colors[slot] = {r, g, b, a}; };
    set(ImGuiCol_Text, 0.90f, 0.89f, 0.87f);
    set(ImGuiCol_TextDisabled, 0.56f, 0.54f, 0.52f);
    set(ImGuiCol_WindowBg, 0.105f, 0.10f, 0.10f);
    set(ImGuiCol_PopupBg, 0.13f, 0.125f, 0.125f);
    set(ImGuiCol_MenuBarBg, 0.075f, 0.07f, 0.07f);
    set(ImGuiCol_Border, 0.22f, 0.21f, 0.20f);
    set(ImGuiCol_FrameBg, 0.17f, 0.165f, 0.16f);
    set(ImGuiCol_FrameBgHovered, 0.23f, 0.22f, 0.21f);
    set(ImGuiCol_FrameBgActive, 0.28f, 0.26f, 0.24f);
    set(ImGuiCol_TitleBg, 0.075f, 0.07f, 0.07f);
    set(ImGuiCol_TitleBgActive, 0.075f, 0.07f, 0.07f);
    set(ImGuiCol_Button, 0.21f, 0.20f, 0.19f);
    set(ImGuiCol_ButtonHovered, 0.30f, 0.28f, 0.26f);
    set(ImGuiCol_ButtonActive, 0.85f, 0.38f, 0.14f);
    set(ImGuiCol_Header, 0.85f, 0.38f, 0.14f, 0.35f);
    set(ImGuiCol_HeaderHovered, 0.85f, 0.38f, 0.14f, 0.22f);
    set(ImGuiCol_HeaderActive, 0.85f, 0.38f, 0.14f, 0.50f);
    set(ImGuiCol_CheckMark, 1.0f, 0.52f, 0.22f);
    set(ImGuiCol_SliderGrab, 1.0f, 0.52f, 0.22f);
    set(ImGuiCol_Separator, 0.22f, 0.21f, 0.20f);
    set(ImGuiCol_SeparatorHovered, 0.85f, 0.38f, 0.14f);
    set(ImGuiCol_SeparatorActive, 1.0f, 0.52f, 0.22f);
    set(ImGuiCol_Tab, 0.075f, 0.07f, 0.07f);
    set(ImGuiCol_TabHovered, 0.30f, 0.20f, 0.15f);
    set(ImGuiCol_TabSelected, 0.105f, 0.10f, 0.10f);
    set(ImGuiCol_TabSelectedOverline, 1.0f, 0.52f, 0.22f);
    set(ImGuiCol_TabDimmed, 0.075f, 0.07f, 0.07f);
    set(ImGuiCol_TabDimmedSelected, 0.105f, 0.10f, 0.10f);
    set(ImGuiCol_TabDimmedSelectedOverline, 0.35f, 0.30f, 0.27f);
    set(ImGuiCol_DockingPreview, 1.0f, 0.52f, 0.22f, 0.5f);
    set(ImGuiCol_TextSelectedBg, 0.85f, 0.38f, 0.14f, 0.45f);
    set(ImGuiCol_ScrollbarBg, 0, 0, 0, 0);
    set(ImGuiCol_ModalWindowDimBg, 0, 0, 0, 0.6f);
    s.ScaleAllSizes(scale);
    s.FontScaleDpi = scale;
}

}  // namespace

Editor::Editor(App& app, std::string projectsFolder, const Project* project)
    : app_(app), projectsFolder_(std::move(projectsFolder)), pictures_(app.renderer()) {
    SDL_SetLogOutputFunction(logToConsole, nullptr);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.IniFilename = nullptr;
#ifndef __EMSCRIPTEN__  // nothing is kept there
    if (!app.capturing())  // captures always use the default layout
        if (char* folder = SDL_GetPrefPath("kiln", "editor")) {
            layoutFile_ = std::string(folder) + "layout.ini";
            SDL_free(folder);
            io.IniFilename = layoutFile_.c_str();
        }
#endif
    if (!std::filesystem::exists(KILN_FONT) || !io.Fonts->AddFontFromFileTTF(KILN_FONT, 16)) io.Fonts->AddFontDefault();
    if (std::filesystem::exists(KILN_CODE_FONT)) codeFont_ = io.Fonts->AddFontFromFileTTF(KILN_CODE_FONT, 16);
    float scale = SDL_GetWindowDisplayScale(app.window()) / std::max(SDL_GetWindowPixelDensity(app.window()), 0.1f);
    applyStyle(scale > 0 ? scale : 1);
    ImGui_ImplSDL3_InitForOpenGL(app.window(), app.context());
#ifdef __EMSCRIPTEN__
    ImGui_ImplOpenGL3_Init("#version 300 es");
#else
    ImGui_ImplOpenGL3_Init("#version 330 core");
#endif

    refreshProjects();
    if (project) openProject(*project);
}

Editor::~Editor() {
    player_.reset();
    session_.reset();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_SetLogOutputFunction(SDL_GetDefaultLogOutputFunction(), nullptr);
}

bool Editor::attempt(const std::function<void()>& action) {
    try {
        action();
        return true;
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        return false;
    }
}

void Editor::refreshProjects() {
    std::vector<std::string> problems;
    projects_ = Project::list(projectsFolder_, problems);
    // Your own come first, the last one you worked on at the top.
    std::stable_sort(projects_.begin(), projects_.end(), [](const Project& a, const Project& b) {
        return a.sample != b.sample ? b.sample : !a.sample && a.changed() > b.changed();
    });
    pictures_.clear();
    for (const std::string& p : problems) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", p.c_str());
}

void Editor::openProject(const Project& project) {
    attempt([&] {
        const GameType* type = findGameType(project.game);
        if (!type) throw std::runtime_error("project " + project.name + " wants an unknown game: " + project.game);
        stop();
        pictures_.clear();
        treeFilter_.clear();
        session_ = std::make_unique<Session>(project, type, app_.renderer());
        session_->kinds = type->kinds();
        for (Kind k : Level::basicKinds()) {
            if (type->runsScripts())
                k.fields.insert(k.fields.begin(), Level::scriptFields().begin(), Level::scriptFields().end());
            session_->kinds.push_back(std::move(k));
        }
        Kind prefab{"prefab", "a copy of a prefab. it changes when the prefab does", {Level::rotationField()}};
        if (type->runsScripts()) prefab.fields.insert(prefab.fields.begin(), Level::scriptFields().front());
        session_->kinds.push_back(std::move(prefab));
        std::vector<std::string> scenes = project.scenes();
        bool hasStart = std::find(scenes.begin(), scenes.end(), project.start) != scenes.end();
        if (hasStart || !scenes.empty()) openScene(hasStart ? project.start : scenes.front());
    });
}

Expanded Editor::Session::expanded(const Document::Entities& entities) const {
    return expand(entities, [this](const std::string& name) {
        // The file could still say otherwise until it is saved.
        if (inPrefab && name == scene) throw std::runtime_error("a prefab cannot contain itself");
        return project.prefab(name);
    });
}

void Editor::openScene(const std::string& name, bool prefab) {
    stop();
    Session& s = *session_;
    const std::string scene = s.scene;
    const bool inPrefab = s.inPrefab;
    const bool opened = attempt([&] {
        // Everything that can fail comes first, so a broken file changes nothing.
        s.scene = name;
        s.inPrefab = prefab;
        Document fresh;
        fresh.open(s.path());
        Expanded source = s.expanded(fresh.entities());
        auto level = s.type->load(source.entities, s.assets);
        s.document = std::move(fresh);
        s.level = std::move(level);
        s.levelSource = std::move(source);
        s.levelDocument = s.document.entities();
        s.levelRevision = s.document.revision();
        if (!prefab) s.backTo = name;
        dragAxis_ = -1;
        treeFilter_.clear();
        frameSelection();
        SDL_Log("opened %s / %s%s, %zu entities", s.project.name.c_str(), prefab ? "prefab " : "", name.c_str(),
                s.levelSource.entities.size());
    });
    if (!opened) s.scene = scene, s.inPrefab = inPrefab;
}

void Editor::leavePrefab() {
    guarded([this] {
        std::string scene = session_->backTo;
        if (scene.empty()) scene = session_->project.start;
        openScene(scene);
    });
}

void Editor::rebuildLevel() {
    Session& s = *session_;
    if (s.scene.empty() || s.levelRevision == s.document.revision()) return;
    try {
        Expanded source = s.expanded(s.document.entities());
        s.level = s.type->load(source.entities, s.assets);
        s.levelSource = std::move(source);
        s.levelDocument = s.document.entities();
    } catch (const std::exception& e) {
        // Not possible in this game, for example a second player.
        std::string what = e.what();
        if (what.starts_with("line ")) what = what.substr(what.find(": ") + 2);
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "undone: %s", what.c_str());
        s.document.reject(s.levelDocument);
    }
    s.levelRevision = s.document.revision();
}

bool Editor::unsaved() const {
    return session_ && (session_->document.dirty() || session_->scriptText != session_->scriptSaved);
}

bool Editor::save() {
    if (!session_) return false;
    return attempt([&] {
        Session& s = *session_;
        if (s.scriptText != s.scriptSaved) {
            writeText(s.project.scriptPath(s.script), s.scriptText);
            s.scriptSaved = s.scriptText;
            SDL_Log("saved %s.lua", s.script.c_str());
        }
        if (s.document.dirty()) {
            s.document.save();
            SDL_Log("saved %s", s.scene.c_str());
        }
    });
}

void Editor::openScript(const std::string& name) {
    Session& s = *session_;
    showScript_ = true;
    if (name == s.script) return;
    attempt([&] {
        // Scripts are small: switching saves the last one instead of asking.
        if (s.scriptText != s.scriptSaved) writeText(s.project.scriptPath(s.script), s.scriptText);
        s.scriptText = s.scriptSaved = readText(s.project.scriptPath(name));
        s.script = name;
    });
}

void Editor::play(bool bot) {
    Session& s = *session_;
    if (s.scene.empty()) return;
    if (s.inPrefab) {
        SDL_Log("a prefab cannot be played, go back to a scene first");
        return;
    }
    s.document.endEdit();
    dragAxis_ = -1;
    s.stage = std::make_unique<Stage>(app_.renderer(), s.assets, app_.audio());
    s.stage->inEditor = true;
    s.stage->scenes = s.project.scenes();
    // The scene on screen plays as it is, saved or not.
    s.stage->loadScene = [&s](const std::string& name) {
        return name == s.scene ? s.expanded(s.document.entities()).entities : s.project.scene(name);
    };
    s.stage->loadPrefab = [&s](const std::string& name) { return s.project.prefab(name); };
    s.stage->loadScript = [&s](const std::string& name) {
        return name == s.script ? s.scriptText : readText(s.project.scriptPath(name));
    };
    s.type->start(*s.stage, s.scene, bot);
    paused_ = false;
    setEngaged(!bot);
}

void Editor::stop() {
    if (session_) session_->stage.reset();
    paused_ = false;
    setEngaged(false);
}

void Editor::setEngaged(bool on) {
    engaged_ = on;
    if (session_ && session_->stage) session_->stage->input.releaseAll();
    if (!on) app_.captureMouse(false);
}

void Editor::guarded(std::function<void()> action) {
    if (!unsaved()) return action();
    setEngaged(false);
    pending_ = std::move(action);
    askUnsaved_ = true;
}

bool Editor::mayClose(App&) {
    if (!unsaved()) return true;
    guarded([this] { app_.quit(); });
    return false;
}

void Editor::mouseLost(App&) {
    if (!player_) setEngaged(false);  // a running game gets it back with a click
}

void Editor::run(const Project& project) {
    attempt([&] { player_ = std::make_unique<Player>(app_, project, "", false); });
}

const Kind* Editor::findKind(const std::string& name) const {
    for (const Kind& k : session_->kinds)
        if (k.name == name) return &k;
    return nullptr;
}

Vec3 Editor::inFront() const {
    Vec3 p = eye_ + cameraForward() * 10;
    for (int i = 0; i < 3; ++i) p[i] = std::round(p[i] * 2) / 2;
    return p;
}

void Editor::addEntity(const std::string& kind) {
    EntityDesc d;
    d.kind = kind;
    d.position = inFront();
    session_->document.add(std::move(d));
    scrollTree_ = true;
}

void Editor::addPrefab(const std::string& name) {
    EntityDesc d;
    d.kind = "prefab";
    d.position = inFront();
    // They are made to stand on the ground, so put it where the view meets that.
    if (const Vec3 f = cameraForward(); eye_.y > 0 && f.y < -0.1f) {
        const Vec3 p = eye_ + f * std::min(eye_.y / -f.y, 60.0f);
        d.position = {std::round(p.x * 2) / 2, 0, std::round(p.z * 2) / 2};
    }
    d.set("prefab", name);
    session_->document.add(std::move(d));
    scrollTree_ = true;
}

void Editor::makePrefab(const std::string& name) {
    attempt([&] {
        Session& s = *session_;
        // Its origin is on the ground in the middle.
        Vec3 low{1e30f, 1e30f, 1e30f}, high = -low;
        for (size_t i = 0; i < s.levelSource.entities.size(); ++i) {
            if (!isSelected(i)) continue;
            const Vec3 p = s.levelSource.entities[i].position, reach = reachOf(i);
            for (int k = 0; k < 3; ++k) {
                low[k] = std::min(low[k], p[k] - reach[k]);
                high[k] = std::max(high[k], p[k] + reach[k]);
            }
        }
        auto half = [](float v) { return std::round(v * 2) / 2; };
        const Vec3 origin{half((low.x + high.x) / 2), std::round(low.y * 100) / 100, half((low.z + high.z) / 2)};

        Document::Entities parts = s.document.selectedEntities();
        const bool whole = !s.document.selectedGroup().empty();
        for (EntityDesc& d : parts) {
            place(d, -origin, {});
            if (whole) d.erase("group");
        }
        std::filesystem::create_directories(s.project.folder + "/prefabs");
        saveScene(s.project.prefabPath(name), parts);
        EntityDesc copy;
        copy.kind = "prefab";
        copy.position = origin;
        copy.set("prefab", name);
        s.document.replaceSelected({copy});
        scrollTree_ = true;
        SDL_Log("made the prefab %s", name.c_str());
    });
}

void Editor::unpackPrefab() {
    attempt([&] {
        Session& s = *session_;
        const EntityDesc* d = s.document.selection();
        if (!d || d->kind != "prefab") return;
        Document::Entities parts = unpack(*d, [&](const std::string& name) { return s.project.prefab(name); });
        const std::string group = s.document.freeGroup(*d->find("prefab"));
        if (parts.size() > 1)
            for (EntityDesc& part : parts) part.set("group", group);
        s.document.replaceSelected(std::move(parts));
        scrollTree_ = true;
    });
}

void Editor::event(App& app, const SDL_Event& e) {
    if (player_) return player_->event(app, e);
    if (engaged_ && session_ && session_->stage) {
        if (e.type == SDL_EVENT_KEY_DOWN) {
            // Escape always gives the mouse back, so the game never sees it.
            if (e.key.scancode == SDL_SCANCODE_ESCAPE) return setEngaged(false);
            if (e.key.scancode == SDL_SCANCODE_F5) return stop();
        }
        bool input = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP || e.type == SDL_EVENT_MOUSE_MOTION ||
                     e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL ||
                     e.type == SDL_EVENT_TEXT_INPUT;
        session_->stage->input.handle(e);
        if (e.type == SDL_EVENT_KEY_UP) ImGui_ImplSDL3_ProcessEvent(&e);  // it may have seen the key go down
        if (input) return;
    }
    ImGui_ImplSDL3_ProcessEvent(&e);
}

void Editor::frame(App& app, float dt) {
    if (player_) {
        if (!attempt([&] { player_->frame(app, dt); }) || player_->finished()) {
            player_.reset();
            app.captureMouse(false);
        }
        return;
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    pictures_.beginFrame();
    if (session_) {
        menuBar();
        shortcuts();
    }
    if (session_) {  // the menu can close it
        dockspace();
        rebuildLevel();
        viewport(dt);
        sceneTree();
        inspector();
        files();
        console();
        scriptPanel();
    } else {
        hub();
    }
    dialogs();
    ImGui::Render();
    app.renderer().clearWindow(app.width(), app.height(), {0.06f, 0.055f, 0.055f});
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

#ifdef __EMSCRIPTEN__
    // The page asks before it closes once there is something to lose.
    if (unsaved() && !warned_) {
        warned_ = true;
        EM_ASM({ Module.kilnTouched = true; });
    }
#endif
    const Session* s = session_.get();
    std::string title = !s ? "kiln" : s->project.name + (s->inPrefab ? " / prefab " : " / ") + s->scene + (unsaved() ? " *" : "") + " - kiln";
    if (title != SDL_GetWindowTitle(app.window())) SDL_SetWindowTitle(app.window(), title.c_str());
}
