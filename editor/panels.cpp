#include "editor.h"
#include "imgui.h"
#include "imgui_internal.h"  // dock builder
#include "imgui_stdlib.h"
#include <cctype>
#include <chrono>
#include <filesystem>
#include <map>
#include <numeric>

using namespace kiln;

std::vector<Editor::LogLine>& editorLog();

namespace {
const ImVec4 kAccent{1.0f, 0.52f, 0.22f, 1};
const ImVec4 kError{1.0f, 0.42f, 0.38f, 1};

bool accentButton(const char* label, ImVec2 size = {0, 0}) {
    ImGui::PushStyleColor(ImGuiCol_Button, {0.78f, 0.34f, 0.11f, 1});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.90f, 0.42f, 0.16f, 1});
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(2);
    return clicked;
}
bool dangerButton(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button, {0.62f, 0.16f, 0.15f, 1});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.78f, 0.22f, 0.20f, 1});
    bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(2);
    return clicked;
}
void selectAll(Document& doc) {
    std::vector<int> all(doc.entities().size());
    std::iota(all.begin(), all.end(), 0);
    doc.select(all);
}
void dimmed(const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
}
std::string ago(std::filesystem::file_time_type time) {
    using namespace std::chrono;
    const auto minutes = duration_cast<std::chrono::minutes>(std::filesystem::file_time_type::clock::now() - time).count();
    auto text = [](long long n, const char* unit) { return std::to_string(n) + " " + unit + (n == 1 ? " ago" : "s ago"); };
    if (minutes < 1) return "just now";
    if (minutes < 60) return text(minutes, "minute");
    if (minutes < 60 * 24) return text(minutes / 60, "hour");
    return text(minutes / (60 * 24), "day");
}
/// What tells an entity apart from others of its kind.
std::string detailOf(const EntityDesc& d) {
    if (const std::string* name = d.find("name")) return *name;
    if (const std::string* prefab = d.find("prefab")) return *prefab;
    if (const std::string* script = d.find("script")) return *script + ".lua";
    if (const std::string* mesh = d.find("mesh")) return *mesh;
    return formatVec3(d.position);
}
void heading(const char* text, float scale) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * scale);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
}
}  // namespace

void Editor::hub() {
    const ImGuiViewport* v = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(v->WorkPos);
    ImGui::SetNextWindowSize(v->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("hub", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);

    const float em = ImGui::GetFontSize(), gap = em * 1.2f;
    const float width = std::min(ImGui::GetContentRegionAvail().x - em * 2, em * 72);
    ImGui::SetCursorPos({(v->WorkSize.x - width) / 2, v->WorkSize.y * 0.06f});
    ImGui::BeginChild("page", {width + em * 0.6f + ImGui::GetStyle().ScrollbarSize, ImGui::GetContentRegionAvail().y});
    const float top = ImGui::GetCursorPosY();
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    heading("kiln", 3.2f);
    ImGui::PopStyleColor();
    ImGui::TextDisabled("a small 3d game engine");
#ifdef __EMSCRIPTEN__
    ImGui::TextDisabled("this is the browser version: what you make here is gone when you close the tab.");
#endif
    const float bottom = ImGui::GetCursorPosY();
    ImGui::SetCursorPos({width - em * 11, top + em * 0.8f});
    if (accentButton("+ New project", {em * 11, em * 2.6f})) askProject_ = true;
    ImGui::SetCursorPosY(bottom);

    if (!editorLog().empty() && editorLog().back().error)
        ImGui::TextColored(kError, "%s", editorLog().back().text.c_str());

    const int columns = std::max(1, int((width + gap) / (em * 19 + gap)));
    const float card = (width - gap * float(columns - 1)) / float(columns);
    auto grid = [&](bool samples) {
        int shown = 0;
        for (const Project& p : projects_) {
            if (p.sample != samples) continue;
            if (shown++ % columns > 0) ImGui::SameLine(0, gap);
            projectCard(p, card);
        }
        return shown;
    };
    ImGui::Dummy({0, em * 0.6f});
    heading("Your projects", 1.25f);
    if (grid(false) == 0) dimmed("Nothing here yet. Start a new project, or make a copy of a sample to play around with.");
    ImGui::Dummy({0, em * 0.6f});
    heading("Samples", 1.25f);
    if (grid(true) == 0) dimmed("There are no samples in this folder.");
    ImGui::Dummy({0, em});
    ImGui::EndChild();
    ImGui::End();

    newProjectDialog();
    projectDialogs();
    // Only now, because it can change the list that was just drawn.
    if (auto action = std::move(chosen_)) {
        chosen_ = nullptr;
        action();
    }
}

void Editor::projectCard(const Project& p, float width) {
    const GameType* type = findGameType(p.game);
    const ImGuiStyle& style = ImGui::GetStyle();
    const float em = ImGui::GetFontSize(), picture = width * float(Pictures::kHeight) / float(Pictures::kWidth);
    ImGui::PushID(p.folder.c_str());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, {0.14f, 0.135f, 0.135f, 1});
    const float height = picture + em * 2.9f + ImGui::GetFrameHeight() + em * 1.5f;
    ImGui::BeginChild("card", {width, height}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // The picture is a big button.
    const ImVec2 corner = ImGui::GetCursorScreenPos(), end{corner.x + width, corner.y + picture};
    if (ImGui::InvisibleButton("picture", {width, picture}) && type) chosen_ = [this, p] { openProject(p); };
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (const unsigned image = pictures_.ofProject(p))
        draw->AddImageRounded(ImTextureID(image), corner, end, {0, 0}, {1, 1}, IM_COL32_WHITE, style.ChildRounding,
                              ImDrawFlags_RoundCornersTop);
    if (hovered) {
        draw->AddRectFilled(corner, end, IM_COL32(0, 0, 0, 90), style.ChildRounding, ImDrawFlags_RoundCornersTop);
        const char* hint = type ? "open in the editor" : "this version does not know this game";
        const ImVec2 size = ImGui::CalcTextSize(hint);
        draw->AddText({(corner.x + end.x - size.x) / 2, (corner.y + end.y - size.y) / 2}, IM_COL32_WHITE, hint);
    }

    ImGui::SetCursorPos({em * 0.8f, picture + em * 0.6f});
    ImGui::BeginGroup();
    heading(p.name.c_str(), 1.15f);
    const size_t scenes = p.scenes().size();
    std::string about = p.game + ", " + std::to_string(scenes) + (scenes == 1 ? " scene" : " scenes");
    if (!p.sample) about += ", " + ago(p.changed());
    ImGui::TextDisabled("%s", about.c_str());
    if (type) ImGui::SetItemTooltip("%s", type->description().c_str());
    ImGui::BeginDisabled(!type);
    if (accentButton("Edit")) chosen_ = [this, p] { openProject(p); };
    ImGui::SameLine();
    if (ImGui::Button("Play")) chosen_ = [this, p] { run(p); };
    ImGui::EndDisabled();
    ImGui::SameLine(width - em * 1.6f - ImGui::CalcTextSize("...").x - style.FramePadding.x * 2);
    ImGui::PopStyleVar();
    if (ImGui::Button("...")) ImGui::OpenPopup("more");
    ImGui::SetItemTooltip(p.sample ? "copy" : "copy, rename, delete");
    if (ImGui::BeginPopup("more")) {
        if (ImGui::MenuItem("Make a copy"))
            chosen_ = [this, p] {
                attempt([&] { p.copy(); });
                refreshProjects();
            };
        if (!p.sample) {
            if (ImGui::MenuItem("Rename...")) target_ = p, askRename_ = true;
            ImGui::Separator();
            ImGui::PushStyleColor(ImGuiCol_Text, kError);
            if (ImGui::MenuItem("Delete...")) target_ = p, askDelete_ = true;
            ImGui::PopStyleColor();
        }
        ImGui::EndPopup();
    }
    ImGui::EndGroup();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopID();
}

void Editor::newProjectDialog() {
    if (askProject_) {
        dialogError_.clear();
        ImGui::OpenPopup("New project");
    }
    askProject_ = false;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({em * 28, 0});
    if (!ImGui::BeginPopupModal("New project", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::TextDisabled("name");
    if (ImGui::IsWindowAppearing() || typeAgain_) ImGui::SetKeyboardFocusHere();
    typeAgain_ = false;
    ImGui::SetNextItemWidth(-1);
    bool go = ImGui::InputTextWithHint("##name", "my-game", &newProject_, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Dummy({0, em * 0.2f});
    ImGui::TextDisabled("start from");
    const auto& types = gameTypes();
    for (int i = 0; i < int(types.size()); ++i) {
        ImGui::PushID(i);
        const ImVec2 at = ImGui::GetCursorPos();
        if (ImGui::Selectable("##type", newProjectType_ == i, ImGuiSelectableFlags_NoAutoClosePopups, {0, em * 2.9f}))
            newProjectType_ = i;
        const ImVec2 after = ImGui::GetCursorPos();
        ImGui::SetCursorPos({at.x + em * 0.6f, at.y + em * 0.3f});
        ImGui::BeginGroup();
        ImGui::TextUnformatted(types[size_t(i)]->id().c_str());
        ImGui::TextDisabled("%s", types[size_t(i)]->description().c_str());
        ImGui::EndGroup();
        ImGui::SetCursorPos(after);
        ImGui::PopID();
    }
    ImGui::Dummy({0, em * 0.2f});
    if (!dialogError_.empty()) ImGui::TextColored(kError, "%s", dialogError_.c_str());
    go |= accentButton("Create");
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    if (go) {
        try {
            const GameType& type = *types[size_t(newProjectType_)];
            Project p = Project::create(projectsFolder_, newProject_, type.id(), type.starterScene());
            for (const auto& [name, source] : type.starterScripts()) writeText(p.scriptPath(name), source);
            newProject_.clear();
            ImGui::CloseCurrentPopup();
            chosen_ = [this, p] {
                refreshProjects();
                openProject(p);
            };
        } catch (const std::exception& e) {
            dialogError_ = e.what();
            typeAgain_ = true;
        }
    }
    ImGui::EndPopup();
}

void Editor::projectDialogs() {
    auto center = [] {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    };
    // Closes the dialog if the action works, and shows what went wrong if not.
    auto confirm = [&](const std::function<void()>& action) {
        try {
            action();
            ImGui::CloseCurrentPopup();
            chosen_ = [this] { refreshProjects(); };
        } catch (const std::exception& e) {
            dialogError_ = e.what();
            typeAgain_ = true;
        }
    };
    auto error = [&] {
        if (!dialogError_.empty()) ImGui::TextColored(kError, "%s", dialogError_.c_str());
    };

    if (askRename_) {
        newName_ = target_.name;
        dialogError_.clear();
        ImGui::OpenPopup("Rename project");
    }
    askRename_ = false;
    center();
    if (ImGui::BeginPopupModal("Rename project", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing() || typeAgain_) ImGui::SetKeyboardFocusHere();
        typeAgain_ = false;
        bool go = ImGui::InputText("##name", &newName_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        error();
        go |= accentButton("Rename");
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        else if (go && newName_ == target_.name) ImGui::CloseCurrentPopup();
        else if (go) confirm([&] { target_.rename(newName_); });
        ImGui::EndPopup();
    }

    if (askDelete_) {
        dialogError_.clear();
        ImGui::OpenPopup("Delete project");
    }
    askDelete_ = false;
    center();
    if (ImGui::BeginPopupModal("Delete project", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Delete \"%s\" with all its scenes and files?", target_.name.c_str());
#ifdef __EMSCRIPTEN__
        ImGui::TextDisabled("This cannot be undone.");
#else
        ImGui::TextDisabled("It goes to your trash, so you can still get it back.");
#endif
        error();
        ImGui::Dummy({0, 4});
        const bool go = dangerButton("Delete");
        ImGui::SameLine();
        // Enter does nothing here on purpose.
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        else if (go) confirm([&] { target_.remove(); });
        ImGui::EndPopup();
    }
}

void Editor::addMenu() {
    const size_t last = session_->kinds.size() - 1;  // prefab, which comes below
    const size_t own = last - Level::basicKinds().size();
    for (size_t i = 0; i < last; ++i) {
        if (i == own && own > 0) ImGui::Separator();
        const Kind& k = session_->kinds[i];
        if (ImGui::MenuItem(k.name.c_str())) addEntity(k.name);
        ImGui::SetItemTooltip("%s", k.help.c_str());
    }
    ImGui::Separator();
    if (ImGui::BeginMenu("prefab")) {
        const std::vector<std::string> prefabs = session_->project.prefabs();
        for (const std::string& name : prefabs)
            if (ImGui::MenuItem(name.c_str())) addPrefab(name);
        if (prefabs.empty()) ImGui::TextDisabled("select something and pick Make prefab");
        ImGui::EndMenu();
    }
}

std::function<void()> Editor::objectMenu() {
    std::function<void()> action;
    Document& doc = session_->document;
    const bool editable = !session_->stage, any = !doc.selected().empty();
    const EntityDesc* d = doc.selection();
    const bool grouped = std::any_of(doc.selected().begin(), doc.selected().end(),
                                     [&](int i) { return doc.entities()[size_t(i)].has("group"); });
    auto item = [&](const char* label, const char* keys, bool enabled) { return ImGui::MenuItem(label, keys, false, enabled); };
    if (item("Duplicate", "Ctrl+D", editable && any)) action = [&doc] { doc.duplicate(); };
    if (item("Delete", "Del", editable && any)) action = [&doc] { doc.removeSelected(); };
    ImGui::Separator();
    if (item("Group", "Ctrl+G", editable && doc.selected().size() > 1 && doc.selectedGroup().empty()))
        action = [&doc] { doc.group(); };
    if (item("Ungroup", "Ctrl+Shift+G", editable && grouped)) action = [&doc] { doc.ungroup(); };
    ImGui::Separator();
    if (d && d->kind == "prefab") {
        if (item("Edit prefab", nullptr, editable))
            action = [this, name = *d->find("prefab")] { guarded([this, name] { openScene(name, true); }); };
        if (item("Unpack prefab", nullptr, editable)) action = [this] { unpackPrefab(); };
        ImGui::SetItemTooltip("turns this copy into normal objects");
    } else if (item("Make prefab...", nullptr, editable && any)) {
        action = [this] { askPrefab_ = true; };
    }
    return action;
}

void Editor::menuBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    Document& doc = session_->document;
    const bool editable = !session_->stage && !session_->scene.empty();
    bool close = false;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New scene...")) askScene_ = true;
        if (session_->type->runsScripts() && ImGui::MenuItem("New script...")) askScript_ = true;
        if (ImGui::MenuItem("Save", "Ctrl+S", false, unsaved())) save();
        ImGui::Separator();
        if (ImGui::MenuItem("Back to projects")) close = true;
#ifndef __EMSCRIPTEN__
        if (ImGui::MenuItem("Quit")) guarded([this] { app_.quit(); });
#endif
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, editable && doc.canUndo())) doc.undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, editable && doc.canRedo())) doc.redo();
        ImGui::Separator();
        if (ImGui::MenuItem("Select all", "Ctrl+A", false, editable)) selectAll(doc);
        if (auto action = objectMenu()) action();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Add", editable)) {
        addMenu();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Focus", "F")) frameSelection();
        ImGui::MenuItem("Grid", nullptr, &showGrid_);
        ImGui::MenuItem("Colliders", nullptr, &showColliders_);
        if (ImGui::MenuItem("Mute", nullptr, app_.audio().muted())) app_.audio().setMuted(!app_.audio().muted());
        ImGui::Separator();
        if (ImGui::MenuItem("Reset layout")) resetLayout_ = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Keys and mouse", "F1")) showKeys_ = true;
        ImGui::EndMenu();
    }
    std::string title = session_->project.name + (session_->inPrefab ? " / prefab " : " / ") + session_->scene + (unsaved() ? " *" : "");
    float x = (ImGui::GetWindowWidth() - ImGui::CalcTextSize(title.c_str()).x) / 2;
    ImGui::SameLine(std::max(x, ImGui::GetCursorPosX() + 20));
    ImGui::TextDisabled("%s", title.c_str());
    ImGui::EndMainMenuBar();
    if (close) guarded([this] {
        stop();
        session_.reset();
        refreshProjects();
    });
}

void Editor::shortcuts() {
    // Menus only close on escape by themselves with keyboard navigation on.
    if (!engaged_ && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
        return ImGui::ClosePopupsExceptModals();
    if (!session_ || engaged_ || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return;
    auto chord = [](ImGuiKeyChord c) { return ImGui::IsKeyChordPressed(c); };
    // These two also work while typing in a script.
    if (chord(ImGuiMod_Ctrl | ImGuiKey_S)) save();
    if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
        ImGui::ClearActiveID();
        session_->stage ? stop() : play(false);
    }
    if (ImGui::GetIO().WantTextInput) return;
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) showKeys_ = true;
    if (session_->stage || session_->scene.empty() || flying_ || dragAxis_ >= 0) return;
    Document& doc = session_->document;
    if (chord(ImGuiMod_Ctrl | ImGuiKey_Z)) doc.undo();
    if (chord(ImGuiMod_Ctrl | ImGuiKey_Y) || chord(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) doc.redo();
    if (chord(ImGuiMod_Ctrl | ImGuiKey_D)) doc.duplicate();
    if (chord(ImGuiKey_Delete)) doc.removeSelected();
    if (chord(ImGuiMod_Ctrl | ImGuiKey_A)) selectAll(doc);
    if (chord(ImGuiMod_Ctrl | ImGuiKey_G)) doc.group();
    if (chord(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_G)) doc.ungroup();
    if (chord(ImGuiKey_Escape)) doc.select({});
    if (chord(ImGuiKey_F)) frameSelection();
    if (chord(ImGuiKey_W)) tool_ = Tool::Move;
    if (chord(ImGuiKey_E)) tool_ = Tool::Rotate;
    if (chord(ImGuiKey_R)) tool_ = Tool::Scale;
}

void Editor::dockspace() {
    ImGuiID root = ImGui::GetID("kiln-dock");
    if (resetLayout_ || !ImGui::DockBuilderGetNode(root)) {
        resetLayout_ = false;
        ImGui::DockBuilderRemoveNode(root);
        ImGui::DockBuilderAddNode(root, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(root, ImGui::GetMainViewport()->WorkSize);
        ImGuiID middle = root, left, right, bottom;
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.18f, &left, &middle);
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.29f, &right, &middle);
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, 0.24f, &bottom, &middle);
        ImGui::DockBuilderDockWindow("Scene", left);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Files", bottom);
        ImGui::DockBuilderDockWindow("Console", bottom);
        ImGui::DockBuilderDockWindow("Viewport", middle);
        ImGui::DockBuilderDockWindow("Script", middle);
        ImGui::DockBuilderFinish(root);
        showFiles_ = 3;  // the tabs have to exist first
    }
    ImGui::DockSpaceOverViewport(root, ImGui::GetMainViewport());
}

void Editor::sceneTree() {
    if (ImGui::Begin("Scene") && !session_->scene.empty()) {
        Document& doc = session_->document;
        ImGui::BeginDisabled(session_->stage != nullptr);
        if (accentButton("+ Add", {-1, 0})) ImGui::OpenPopup("add");
        if (ImGui::BeginPopup("add")) {
            addMenu();
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", "search", &treeFilter_, ImGuiInputTextFlags_EscapeClearsAll);
        auto contains = [&](const std::string& text) {
            return std::search(text.begin(), text.end(), treeFilter_.begin(), treeFilter_.end(), [](char a, char b) {
                       return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                   }) != text.end();
        };
        std::function<void()> action;  // from the menu, after the list is drawn
        // Ctrl adds one, shift everything from the last one that was clicked.
        auto choose = [&](const std::vector<int>& items) {
            static int anchor = 0;
            const ImGuiIO& io = ImGui::GetIO();
            if (io.KeyCtrl) {
                doc.toggle(items);
            } else if (io.KeyShift && !doc.selected().empty()) {
                std::vector<int> range = items;
                for (int i = std::min(anchor, items.front()); i <= std::max(anchor, items.back()); ++i) range.push_back(i);
                doc.select(range);
                return;  // the next one starts from the same place
            } else {
                doc.select(items);
            }
            anchor = items.front();
        };
        auto mouse = [&](const std::vector<int>& items) {
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) frameSelection();
            if (ImGui::BeginPopupContextItem("menu")) {
                if (ImGui::IsWindowAppearing() && !doc.isSelected(items.front())) doc.select(items);
                if (ImGui::MenuItem("Focus", "F")) frameSelection();
                if (auto picked = objectMenu()) action = picked;
                ImGui::EndPopup();
            }
        };
        // The first thing that a line of the scene became.
        const std::vector<int>& owner = session_->levelSource.owner;
        auto row = [&](int i) {
            const EntityDesc& d = doc.entities()[size_t(i)];
            ImGui::PushID(i);
            if (ImGui::Selectable("##row", doc.isSelected(i), ImGuiSelectableFlags_AllowDoubleClick)) choose({i});
            mouse({i});
            if (scrollTree_ && doc.isSelected(i)) {
                ImGui::SetScrollHereY();
                scrollTree_ = false;
            }
            // A dot in the colour of the thing.
            ImGui::SameLine(0, 0);
            const float size = ImGui::GetFontSize();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 middle{at.x + size * 0.4f, at.y + size * 0.5f};
            ImVec4 color{0.55f, 0.53f, 0.51f, 1};
            const size_t first = size_t(std::lower_bound(owner.begin(), owner.end(), i) - owner.begin());
            if (Level* level = session_->level.get(); level && first < owner.size() && owner[first] == i) {
                const Entity e = level->entities[first];
                if (const MeshRenderer* m = level->registry.tryGet<MeshRenderer>(e))
                    color = {m->material.color.x, m->material.color.y, m->material.color.z, 1};
                else if (const PointLight* l = level->registry.tryGet<PointLight>(e))
                    color = {std::min(l->color.x, 1.0f), std::min(l->color.y, 1.0f), std::min(l->color.z, 1.0f), 1};
            }
            ImGui::GetWindowDrawList()->AddCircleFilled(middle, size * 0.27f, ImGui::GetColorU32(color));
            ImGui::Dummy({size, size});
            ImGui::SameLine(0, size * 0.2f);
            ImGui::TextUnformatted(d.kind.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%s", detailOf(d).c_str());
            ImGui::PopID();
        };

        std::map<std::string, std::vector<int>> groups;
        for (int i = 0; i < int(doc.entities().size()); ++i)
            if (const std::string* group = doc.entities()[size_t(i)].find("group")) groups[*group].push_back(i);
        ImGui::BeginChild("list");
        for (int i = 0; i < int(doc.entities().size()); ++i) {
            const EntityDesc& d = doc.entities()[size_t(i)];
            const std::string* group = d.find("group");
            if (!treeFilter_.empty()) {  // matches without their groups
                if (contains(d.kind) || contains(detailOf(d)) || (group && contains(*group))) row(i);
                continue;
            }
            if (!group) {
                row(i);
                continue;
            }
            const std::vector<int>& members = groups[*group];
            if (members.front() != i) continue;  // it was drawn with the first one
            const auto chosen = std::count_if(members.begin(), members.end(), [&](int k) { return doc.isSelected(k); });
            const bool whole = size_t(chosen) == members.size();
            if (scrollTree_ && chosen > 0 && !whole) ImGui::SetNextItemOpen(true);
            const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                                             (whole ? ImGuiTreeNodeFlags_Selected : 0);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});  // the arrow goes where others have their dot
            const bool open = ImGui::TreeNodeEx(group->c_str(), flags, "%s", group->c_str());
            ImGui::PopStyleVar();
            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) choose(members);
            if (scrollTree_ && whole) {
                ImGui::SetScrollHereY();
                scrollTree_ = false;
            }
            mouse(members);
            ImGui::SameLine();
            ImGui::TextDisabled("%zu", members.size());
            if (!open) continue;
            for (int k : members) row(k);
            ImGui::TreePop();
        }
        ImGui::EndChild();
        if (action) action();
    }
    ImGui::End();
}

void Editor::fieldEditor(const Field& field) {
    Document& doc = session_->document;
    const EntityDesc before = *doc.selection();
    const std::string* text = before.find(field.key);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (text) ImGui::TextUnformatted(field.key.c_str());
    else ImGui::TextDisabled("%s", field.key.c_str());
    if (!field.help.empty()) ImGui::SetItemTooltip("%s", field.help.c_str());
    ImGui::TableNextColumn();
    ImGui::PushID(field.key.c_str());

    // Widgets that are dragged or typed in count as one change until let go.
    auto track = [&](bool changed, const std::string& value) {
        if (changed) doc.edit()->set(field.key, value);
        if (ImGui::IsItemDeactivated()) doc.endEdit();
    };
    auto once = [&](const std::function<void(EntityDesc&)>& change) {
        change(*doc.edit());
        doc.endEdit();
    };
    EntityDesc shown = before;
    if (!text) shown.set(field.key, field.fallback);
    const bool optional = field.fallback.empty();

    if (field.type == Field::Type::Flag) {
        bool on = text != nullptr;
        if (ImGui::Checkbox("##v", &on)) once([&](EntityDesc& d) { on ? d.set(field.key, "1") : d.erase(field.key); });
    } else if (optional && !text) {
        if (field.type == Field::Type::Script || field.type == Field::Type::Texture) {
            const bool script = field.type == Field::Type::Script;
            ImGui::SetNextItemWidth(-0.001f);
            if (ImGui::BeginCombo("##v", "none")) {
                for (const std::string& n : script ? session_->project.scripts() : session_->project.textures())
                    if (ImGui::Selectable(n.c_str())) once([&](EntityDesc& d) { d.set(field.key, n); });
                if (script && ImGui::Selectable("+ new script")) askScript_ = true;
                ImGui::EndCombo();
            }
        } else if (field.type == Field::Type::Text) {
            if (ImGui::Button("Set", {-1, 0}))
                once([&](EntityDesc& d) { d.set(field.key, d.kind); });
        } else if (ImGui::Button("Set", {-1, 0})) once([&](EntityDesc& d) { d.set(field.key, formatVec3(d.position)); });
    } else {
        float reset = text ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x : 0;
        ImGui::SetNextItemWidth(-reset - 0.001f);
        if (field.type == Field::Type::Number) {
            float v = shown.number(field.key, 0);
            bool changed = ImGui::DragFloat("##v", &v, 0.05f, field.min, 1e6f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            track(changed, formatNumber(v));
        } else if (field.type == Field::Type::Vec3) {
            Vec3 v = shown.vec3(field.key, {});
            bool size = field.key == "size";
            bool changed = ImGui::DragFloat3("##v", &v.x, 0.05f, size ? 0.05f : -1e6f, 1e6f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            track(changed, formatVec3(v));
        } else if (field.type == Field::Type::Color) {
            Vec3 v = shown.vec3(field.key, {});
            bool changed = ImGui::ColorEdit3("##v", &v.x);
            track(changed, formatVec3(v));
            // The popup of the colour picker is not the item itself.
            if (doc.editing() && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) doc.endEdit();
        } else if (field.type == Field::Type::Text) {
            std::string v = *text;
            bool changed = ImGui::InputText("##v", &v, ImGuiInputTextFlags_CharsNoBlank);
            // These would end the value in the scene file.
            std::erase_if(v, [](char c) { return c == '#' || c == '='; });
            track(changed && !v.empty(), v);
        } else if (field.type == Field::Type::Script) {
            if (ImGui::Button((*text + ".lua").c_str(), {-reset - 0.001f, 0})) openScript(*text);
            ImGui::SetItemTooltip("edit it");
        } else {
            const std::string current = *shown.find(field.key);
            if (ImGui::BeginCombo("##v", current.c_str())) {
                std::vector<std::string> names;
                if (field.type == Field::Type::Texture) {
                    names = session_->project.textures();
                } else {
                    names = {"cube", "sphere"};
                    for (std::string& m : session_->project.meshes()) names.push_back(std::move(m));
                }
                for (const std::string& n : names)
                    if (ImGui::Selectable(n.c_str(), n == current)) once([&](EntityDesc& d) { d.set(field.key, n); });
                ImGui::EndCombo();
            }
        }
        if (text) {
            ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
            if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0})) once([&](EntityDesc& d) { d.erase(field.key); });
            ImGui::SetItemTooltip(optional ? "remove" : "back to the default");
        }
    }
    ImGui::PopID();
}

void Editor::inspectMany() {
    Document& doc = session_->document;
    const std::string group = doc.selectedGroup();
    const std::string count = std::to_string(doc.selected().size()) + " objects";
    heading(group.empty() ? count.c_str() : group.c_str(), 1.25f);
    if (group.empty()) dimmed("selected together. group them to keep them together.");
    else dimmed("a group of " + count + ". double click one in the viewport to pick only that.");
    ImGui::Separator();
    if (ImGui::BeginTable("many", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        auto label = [](const char* text) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(text);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-0.001f);
        };
        if (!group.empty()) {
            label("name");
            ImGui::PushID(group.c_str());
            if (!ImGui::IsAnyItemActive()) groupName_ = group;
            ImGui::InputText("##group", &groupName_, ImGuiInputTextFlags_CharsNoBlank);
            if (ImGui::IsItemDeactivatedAfterEdit() && groupName_ != group && validName(groupName_)) {
                Document::Entities next = doc.selectedEntities();
                const std::string name = doc.freeGroup(groupName_);
                for (EntityDesc& d : next) d.set("group", name);
                doc.editAll(next);
                doc.endEdit();
            }
            ImGui::PopID();
        }
        label("position");
        const Vec3 before = doc.pivot();
        Vec3 p = before;
        if (ImGui::DragFloat3("##position", &p.x, 0.05f, 0, 0, "%.2f") && !(p == before)) {
            Document::Entities next = doc.selectedEntities();
            for (EntityDesc& d : next) place(d, p - before, {});
            doc.editAll(next);
        }
        if (ImGui::IsItemDeactivated()) doc.endEdit();
        ImGui::EndTable();
    }
    ImGui::Separator();
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (group.empty() ? accentButton("Group", {half, 0}) : ImGui::Button("Ungroup", {half, 0}))
        group.empty() ? doc.group() : doc.ungroup();
    ImGui::SameLine();
    if (ImGui::Button("Make prefab...", {half, 0})) askPrefab_ = true;
    if (ImGui::Button("Duplicate", {half, 0})) doc.duplicate();
    ImGui::SameLine();
    if (ImGui::Button("Delete", {half, 0})) doc.removeSelected();
}

void Editor::inspector() {
    std::string edit;  // a prefab to open
    if (ImGui::Begin("Inspector")) {
        Document& doc = session_->document;
        const EntityDesc* d = doc.selection();
        const Kind* kind = d ? findKind(d->kind) : nullptr;
        if (doc.selected().size() > 1) {
            ImGui::BeginDisabled(session_->stage != nullptr);
            inspectMany();
            ImGui::EndDisabled();
        } else if (!d) {
            ImGui::TextDisabled("nothing selected");
            ImGui::TextWrapped("Click something in the viewport or the scene list. Hold ctrl for more than one. "
                               "Use + Add to put in something new.");
        } else {
            if (session_->stage) ImGui::TextColored(kAccent, "playing. stop to edit.");
            ImGui::BeginDisabled(session_->stage != nullptr);
            const bool prefab = d->kind == "prefab" && d->has("prefab");
            heading((prefab ? "prefab " + *d->find("prefab") : d->kind).c_str(), 1.25f);
            if (kind) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", kind->help.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::Separator();
            // The id keeps a text box from carrying over to the next selection.
            ImGui::PushID(doc.selected()[0]);
            auto table = [&](const char* id) {
                if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
                ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5);
                ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
                return true;
            };
            const EntityDesc before = *d;  // a field can change the entity
            if (table("fields")) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("position");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-0.001f);
                Vec3 p = before.position;
                if (ImGui::DragFloat3("##position", &p.x, 0.05f, 0, 0, "%.2f")) doc.edit()->position = p;
                if (ImGui::IsItemDeactivated()) doc.endEdit();
                if (kind)
                    for (const Field& f : kind->fields)
                        if (f.group.empty()) fieldEditor(f);
                ImGui::EndTable();
            }
            std::vector<std::string> groups;
            if (kind)
                for (const Field& f : kind->fields)
                    if (!f.group.empty() && std::find(groups.begin(), groups.end(), f.group) == groups.end())
                        groups.push_back(f.group);
            for (const std::string& group : groups) {
                // Closed at first if nothing in it is set, but looks always matter.
                bool used = group == "look";
                for (const Field& f : kind->fields) used |= f.group == group && before.has(f.key);
                ImGui::PushStyleColor(ImGuiCol_Header, {0.15f, 0.145f, 0.14f, 1});
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, {0.21f, 0.20f, 0.19f, 1});
                const bool open = ImGui::CollapsingHeader(group.c_str(), used ? ImGuiTreeNodeFlags_DefaultOpen : 0);
                ImGui::PopStyleColor(2);
                if (!open) continue;
                if (!table(group.c_str())) continue;
                for (const Field& f : kind->fields)
                    if (f.group == group) fieldEditor(f);
                ImGui::EndTable();
            }
            ImGui::PopID();
            ImGui::Separator();
            float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button("Duplicate", {half, 0})) doc.duplicate();
            ImGui::SameLine();
            if (ImGui::Button("Delete", {half, 0})) doc.removeSelected();
            if (prefab) {
                if (accentButton("Edit prefab", {half, 0})) edit = *before.find("prefab");
                ImGui::SetItemTooltip("changes every copy of it");
                ImGui::SameLine();
                if (ImGui::Button("Unpack", {half, 0})) unpackPrefab();
                ImGui::SetItemTooltip("turns this copy into normal objects");
            } else if (ImGui::Button("Make prefab...", {-0.001f, 0})) {
                askPrefab_ = true;
            }
            ImGui::EndDisabled();
        }
    }
    ImGui::End();
    if (!edit.empty()) guarded([this, edit] { openScene(edit, true); });
}

void Editor::files() {
    std::string open, openPrefab;
    if (ImGui::Begin("Files")) {
        const bool scripts = session_->type->runsScripts();
        const float column = ImGui::GetContentRegionAvail().x / (scripts ? 4 : 3) - ImGui::GetStyle().ItemSpacing.x;
        ImGui::BeginChild("scenes", {column, 0});
        ImGui::TextDisabled("scenes");
        ImGui::SameLine();
        if (ImGui::SmallButton("+ new")) askScene_ = true;
        for (const std::string& name : session_->project.scenes()) {
            const bool current = !session_->inPrefab && name == session_->scene;
            if (ImGui::Selectable(name.c_str(), current) && !current) open = name;
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Open")) open = name;
                if (ImGui::MenuItem("Use as start scene", nullptr, name == session_->project.start))
                    attempt([&] {
                        session_->project.start = name;
                        session_->project.save();
                    });
                ImGui::EndPopup();
            }
            if (name == session_->project.start) {
                ImGui::SameLine();
                ImGui::TextDisabled("(start)");
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (scripts) {
            ImGui::BeginChild("scripts", {column, 0});
            ImGui::TextDisabled("scripts");
            ImGui::SameLine();
            if (ImGui::SmallButton("+ new")) askScript_ = true;
            for (const std::string& name : session_->project.scripts())
                if (ImGui::Selectable((name + ".lua").c_str(), name == session_->script)) openScript(name);
            ImGui::EndChild();
            ImGui::SameLine();
        }
        ImGui::BeginChild("prefabs", {column, 0});
        const bool frozen = session_->stage != nullptr || session_->scene.empty();
        const std::vector<std::string> prefabs = session_->project.prefabs(), meshes = session_->project.meshes();
        ImGui::TextDisabled("prefabs, click to add");
        for (const std::string& name : prefabs) {
            const bool current = session_->inPrefab && name == session_->scene;
            if (ImGui::Selectable(name.c_str(), current) && !frozen && !current) addPrefab(name);
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Add a copy", nullptr, false, !frozen && !current)) addPrefab(name);
                if (ImGui::MenuItem("Edit", nullptr, false, !current)) openPrefab = name;
                ImGui::EndPopup();
            }
        }
        if (prefabs.empty()) dimmed("none yet");
        if (!meshes.empty()) ImGui::TextDisabled("meshes, click to add");
        for (const std::string& name : meshes)
            if (ImGui::Selectable((name + ".obj").c_str()) && !frozen) {
                EntityDesc d;
                d.kind = "mesh";
                d.set("mesh", name);
                d.position = inFront();
                session_->document.add(std::move(d));
                scrollTree_ = true;
            }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("textures");
        ImGui::TextDisabled("textures, click to use");
        const bool takes = !session_->stage && session_->document.selection() &&
                           Level::takesTexture(session_->document.selection()->kind);
        ImGui::BeginDisabled(!takes);
        const float tile = ImGui::GetFontSize() * 3.6f;
        const std::string* current = session_->document.selection() ? session_->document.selection()->find("texture") : nullptr;
        for (const std::string& name : session_->project.textures()) {
            const unsigned image = pictures_.ofFile(session_->project.folder + "/textures/" + name + ".png");
            const bool used = current && *current == name;
            if (used) ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
            const bool clicked = image ? ImGui::ImageButton(name.c_str(), ImTextureID(image), {tile, tile})
                                       : ImGui::Button(name.c_str(), {tile, tile});
            if (used) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s.png", name.c_str());
            if (clicked) {
                session_->document.edit()->set("texture", name);
                session_->document.endEdit();
                break;
            }
            ImGui::SameLine();
            if (ImGui::GetContentRegionAvail().x < tile + ImGui::GetStyle().FramePadding.x * 2) ImGui::NewLine();
        }
        ImGui::EndDisabled();
        ImGui::EndChild();
    }
    ImGui::End();
    if (showFiles_ > 0 && --showFiles_ == 0) ImGui::SetWindowFocus("Files");
    if (!open.empty()) guarded([this, open] { openScene(open); });
    else if (!openPrefab.empty()) guarded([this, openPrefab] { openScene(openPrefab, true); });
}

void Editor::console() {
    static size_t seen = 0;
    auto& lines = editorLog();
    // A new error should not stay hidden behind the files tab.
    for (size_t i = std::min(seen, lines.size()); i < lines.size(); ++i)
        if (lines[i].error) ImGui::SetNextWindowFocus();
    if (ImGui::Begin("Console")) {
        if (ImGui::SmallButton("clear")) lines.clear();
        ImGui::BeginChild("lines");
        for (const LogLine& l : lines) {
            if (l.error) ImGui::PushStyleColor(ImGuiCol_Text, kError);
            ImGui::TextWrapped("%s", l.text.c_str());
            if (l.error) ImGui::PopStyleColor();
        }
        if (lines.size() != seen) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
    }
    ImGui::End();
    seen = lines.size();
}

void Editor::scriptPanel() {
    Session& s = *session_;
    if (s.script.empty()) return;
    if (showScript_) ImGui::SetNextWindowFocus();
    showScript_ = false;
    ImGuiWindowFlags flags = s.scriptText != s.scriptSaved ? ImGuiWindowFlags_UnsavedDocument : 0;
    if (ImGui::Begin("Script", nullptr, flags)) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted((s.script + ".lua").c_str());
        ImGui::SameLine();
        if (accentButton("Save")) save();
        ImGui::SameLine();
        if (s.stage ? ImGui::Button("Stop") : ImGui::Button("Play")) {
            s.stage ? stop() : play(false);
            if (s.stage) ImGui::SetWindowFocus("Viewport");
        }
        ImGui::SameLine();
        ImGui::TextDisabled("F5 plays with what is here, saved or not");
        ImGui::PushFont(static_cast<ImFont*>(codeFont_), 0);
        ImGui::PushID(s.script.c_str());  // each script has its own cursor and undo
        ImGui::InputTextMultiline("##code", &s.scriptText, {-1, -1}, ImGuiInputTextFlags_AllowTabInput);
        ImGui::PopID();
        ImGui::PopFont();
    }
    ImGui::End();
}

bool Editor::nameDialog(const char* title, bool& ask, const std::vector<std::string>& taken) {
    if (ask) {
        newName_.clear();
        dialogError_.clear();
        ImGui::OpenPopup(title);
    }
    ask = false;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return false;
    if (ImGui::IsWindowAppearing() || typeAgain_) ImGui::SetKeyboardFocusHere();
    typeAgain_ = false;
    bool go = ImGui::InputTextWithHint("##name", "name", &newName_, ImGuiInputTextFlags_EnterReturnsTrue);
    if (!dialogError_.empty()) ImGui::TextColored(kError, "%s", dialogError_.c_str());
    go |= accentButton("Create");
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (go) {
        dialogError_ = !validName(newName_) ? "use letters, digits, - and _"
                       : std::find(taken.begin(), taken.end(), newName_) != taken.end() ? "that name is taken" : "";
        go = dialogError_.empty();
        typeAgain_ = !go;
    }
    if (go || cancel) {
        dialogError_.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return go;
}

void Editor::dialogs() {
    auto center = [] {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    };
    if (askUnsaved_) ImGui::OpenPopup("Unsaved changes");
    askUnsaved_ = false;
    center();
    if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("There are changes that are not saved.");
        bool go = false;
        if (accentButton("Save")) go = save();
        ImGui::SameLine();
        if (ImGui::Button("Discard")) go = true;
        ImGui::SameLine();
        bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (go || cancel) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        std::function<void()> action = go ? std::move(pending_) : nullptr;
        if (go || cancel) pending_ = nullptr;
        if (action) action();
    }

    const bool scene = nameDialog("New scene", askScene_, session_ ? session_->project.scenes() : std::vector<std::string>{});
    if (scene && attempt([&] {
            writeText(session_->project.scenePath(newName_), session_->type->starterScene());
        }))
        guarded([this, name = newName_] { openScene(name); });
    const bool script = nameDialog("New script", askScript_, session_ ? session_->project.scripts() : std::vector<std::string>{});
    if (script && attempt([&] {
            std::filesystem::create_directories(session_->project.folder + "/scripts");
            writeText(session_->project.scriptPath(newName_),
                      "-- " + newName_ + "\n\nfunction start()\nend\n\nfunction update(dt)\nend\n");
        }))
        openScript(newName_);

    if (nameDialog("Make prefab", askPrefab_, session_ ? session_->project.prefabs() : std::vector<std::string>{}))
        makePrefab(newName_);

    if (showKeys_) ImGui::OpenPopup("Keys and mouse");
    showKeys_ = false;
    center();
    bool open = true;
    if (ImGui::BeginPopupModal("Keys and mouse", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* const rows[][2] = {{"left click", "select"}, {"ctrl + click", "select more"},
                                       {"double click", "pick one out of a group"}, {"drag an arrow", "move or scale"},
                                       {"right drag", "look around"}, {"right drag + WASD QE", "fly"},
                                       {"middle drag, wheel", "pan, go closer"}, {"W, E, R", "move, rotate, scale"},
                                       {"F", "focus the selection"}, {"Del, Ctrl+D", "delete, duplicate"},
                                       {"Ctrl+G, Ctrl+Shift+G", "group, ungroup"}, {"Ctrl+A", "select all"},
                                       {"Ctrl+Z, Ctrl+Y", "undo, redo"}, {"Ctrl+S", "save"},
                                       {"F5", "play or stop"}, {"escape", "give the mouse back while playing"}};
        if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (const auto& row : rows) {
                ImGui::TableNextColumn();
                ImGui::TextColored(kAccent, "%s", row[0]);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row[1]);
            }
            ImGui::EndTable();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
