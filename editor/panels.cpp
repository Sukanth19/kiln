#include "editor.h"
#include "imgui.h"
#include "imgui_internal.h"  // dock builder
#include "imgui_stdlib.h"
#include <filesystem>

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

    const float em = ImGui::GetFontSize();
    const float width = std::min(ImGui::GetContentRegionAvail().x, em * 62);
    ImGui::SetCursorPos({(v->WorkSize.x - width) / 2, v->WorkSize.y * 0.10f});
    ImGui::BeginChild("page", {width, ImGui::GetContentRegionAvail().y});
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    heading("kiln", 3.2f);
    ImGui::PopStyleColor();
    ImGui::TextDisabled("a small 3d game engine. pick a project or start a new one.");
#ifdef __EMSCRIPTEN__
    ImGui::TextDisabled("this is the browser version: what you make here is gone when you close the tab.");
#endif
    ImGui::Dummy({0, em});

    ImGui::BeginChild("projects", {width * 0.60f, 0});
    heading("Projects", 1.25f);
    if (projects_.empty()) ImGui::TextDisabled("none yet, make one on the right");
    for (const Project& p : projects_) {
        ImGui::PushID(p.folder.c_str());
        ImGui::BeginChild("card", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        heading(p.name.c_str(), 1.15f);
        const GameType* type = findGameType(p.game);
        size_t scenes = p.scenes().size();
        ImGui::TextDisabled("%s  |  %zu %s", p.game.c_str(), scenes, scenes == 1 ? "scene" : "scenes");
        ImGui::TextWrapped("%s", type ? type->description().c_str() : "this version does not know this game");
        ImGui::BeginDisabled(!type);
        bool open = accentButton("Open in editor");
        ImGui::SameLine();
        bool start = ImGui::Button("Play");
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::PopID();
        if (open) {
            openProject(Project(p));
            break;
        }
        if (start) {
            run(Project(p));
            break;
        }
    }
    ImGui::EndChild();

    ImGui::SameLine(0, em * 1.5f);
    ImGui::BeginChild("new", {0, 0});
    heading("New project", 1.25f);
    ImGui::TextDisabled("name");
    ImGui::SetNextItemWidth(-1);
    bool enter = ImGui::InputTextWithHint("##name", "my-game", &newProject_, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Dummy({0, em * 0.2f});
    ImGui::TextDisabled("start from");
    const auto& types = gameTypes();
    for (int i = 0; i < int(types.size()); ++i) {
        ImGui::RadioButton(types[size_t(i)]->id().c_str(), &newProjectType_, i);
        ImGui::Indent();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", types[size_t(i)]->description().c_str());
        ImGui::PopStyleColor();
        ImGui::Unindent();
    }
    ImGui::Dummy({0, em * 0.2f});
    if (accentButton("Create project", {-1, 0}) || enter) {
        try {
            const GameType& type = *types[size_t(newProjectType_)];
            Project p = Project::create(projectsFolder_, newProject_, type.id(), type.starterScene());
            for (const auto& [name, source] : type.starterScripts()) writeText(p.scriptPath(name), source);
            newProject_.clear();
            dialogError_.clear();
            refreshProjects();
            openProject(p);
        } catch (const std::exception& e) {
            dialogError_ = e.what();
        }
    }
    if (!dialogError_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kError);
        ImGui::TextWrapped("%s", dialogError_.c_str());
        ImGui::PopStyleColor();
    }
    if (!editorLog().empty() && editorLog().back().error) {
        ImGui::PushStyleColor(ImGuiCol_Text, kError);
        ImGui::TextWrapped("%s", editorLog().back().text.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::End();
}

void Editor::addMenu() {
    size_t own = session_->kinds.size() - Level::basicKinds().size();
    for (size_t i = 0; i < session_->kinds.size(); ++i) {
        if (i == own && own > 0) ImGui::Separator();
        const Kind& k = session_->kinds[i];
        if (ImGui::MenuItem(k.name.c_str())) addEntity(k.name);
        ImGui::SetItemTooltip("%s", k.help.c_str());
    }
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
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, editable && doc.selection())) doc.duplicate();
        if (ImGui::MenuItem("Delete", "Del", false, editable && doc.selection())) doc.removeSelected();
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
    std::string title = session_->project.name + " / " + session_->scene + (unsaved() ? " *" : "");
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
    if (chord(ImGuiKey_Escape)) doc.select(-1);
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
        ImGui::BeginChild("list");
        for (int i = 0; i < int(doc.entities().size()); ++i) {
            const EntityDesc& d = doc.entities()[size_t(i)];
            ImGui::PushID(i);
            if (ImGui::Selectable("##row", doc.selected() == i, ImGuiSelectableFlags_AllowDoubleClick)) {
                doc.select(i);
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) frameSelection();
            }
            if (scrollTree_ && doc.selected() == i) {
                ImGui::SetScrollHereY();
                scrollTree_ = false;
            }
            ImGui::SameLine(0, 0);
            ImGui::TextUnformatted(d.kind.c_str());
            ImGui::SameLine();
            const std::string* name = d.find("name");
            ImGui::TextDisabled("%s", name ? name->c_str() : formatVec3(d.position).c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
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

void Editor::inspector() {
    if (ImGui::Begin("Inspector")) {
        Document& doc = session_->document;
        const EntityDesc* d = doc.selection();
        const Kind* kind = d ? findKind(d->kind) : nullptr;
        if (!d) {
            ImGui::TextDisabled("nothing selected");
            ImGui::TextWrapped("Click something in the viewport or the scene list. Use + Add to put in something new.");
        } else {
            if (session_->stage) ImGui::TextColored(kAccent, "playing. stop to edit.");
            ImGui::BeginDisabled(session_->stage != nullptr);
            heading(d->kind.c_str(), 1.25f);
            if (kind) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", kind->help.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::Separator();
            // The id keeps a text box from carrying over to the next selection.
            ImGui::PushID(doc.selected());
            if (ImGui::BeginTable("fields", 2, ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5);
                ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("position");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-0.001f);
                Vec3 p = d->position;
                if (ImGui::DragFloat3("##position", &p.x, 0.05f, 0, 0, "%.2f")) doc.edit()->position = p;
                if (ImGui::IsItemDeactivated()) doc.endEdit();
                if (kind)
                    for (const Field& f : kind->fields) fieldEditor(f);
                ImGui::EndTable();
            }
            ImGui::PopID();
            ImGui::Separator();
            float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button("Duplicate", {half, 0})) doc.duplicate();
            ImGui::SameLine();
            if (ImGui::Button("Delete", {half, 0})) doc.removeSelected();
            ImGui::EndDisabled();
        }
    }
    ImGui::End();
}

void Editor::files() {
    std::string open;
    if (ImGui::Begin("Files")) {
        const bool scripts = session_->type->runsScripts();
        const float column = ImGui::GetContentRegionAvail().x / (scripts ? 4 : 3) - ImGui::GetStyle().ItemSpacing.x;
        ImGui::BeginChild("scenes", {column, 0});
        ImGui::TextDisabled("scenes");
        ImGui::SameLine();
        if (ImGui::SmallButton("+ new")) askScene_ = true;
        for (const std::string& name : session_->project.scenes()) {
            if (ImGui::Selectable(name.c_str(), name == session_->scene) && name != session_->scene) open = name;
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
        ImGui::BeginChild("meshes", {column, 0});
        ImGui::TextDisabled("meshes, click to add");
        ImGui::BeginDisabled(session_->stage != nullptr || session_->scene.empty());
        for (const std::string& name : session_->project.meshes())
            if (ImGui::Selectable((name + ".obj").c_str())) {
                EntityDesc d;
                d.kind = "mesh";
                d.set("mesh", name);
                Vec3 p = eye_ + cameraForward() * 10;
                for (int i = 0; i < 3; ++i) d.position[i] = std::round(p[i] * 2) / 2;
                session_->document.add(std::move(d));
                scrollTree_ = true;
            }
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("textures");
        ImGui::TextDisabled("textures, click to use");
        const bool takes = !session_->stage && session_->document.selection() &&
                           Level::takesTexture(session_->document.selection()->kind);
        ImGui::BeginDisabled(!takes);
        for (const std::string& name : session_->project.textures())
            if (ImGui::Selectable((name + ".png").c_str())) {
                session_->document.edit()->set("texture", name);
                session_->document.endEdit();
            }
        ImGui::EndDisabled();
        ImGui::EndChild();
    }
    ImGui::End();
    if (showFiles_ > 0 && --showFiles_ == 0) ImGui::SetWindowFocus("Files");
    if (!open.empty()) guarded([this, open] { openScene(open); });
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
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    bool go = ImGui::InputTextWithHint("##name", "name", &newName_, ImGuiInputTextFlags_EnterReturnsTrue);
    if (!dialogError_.empty()) ImGui::TextColored(kError, "%s", dialogError_.c_str());
    go |= accentButton("Create");
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (go) {
        dialogError_ = !validName(newName_) ? "use letters, digits, - and _"
                       : std::find(taken.begin(), taken.end(), newName_) != taken.end() ? "that name is taken" : "";
        go = dialogError_.empty();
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

    if (showKeys_) ImGui::OpenPopup("Keys and mouse");
    showKeys_ = false;
    center();
    bool open = true;
    if (ImGui::BeginPopupModal("Keys and mouse", &open, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* const rows[][2] = {{"left click", "select"}, {"drag an arrow", "move or scale"},
                                       {"right drag", "look around"}, {"right drag + WASD QE", "fly"},
                                       {"middle drag, wheel", "pan, go closer"}, {"W, E, R", "move, rotate, scale"},
                                       {"F", "focus the selection"}, {"Del, Ctrl+D", "delete, duplicate"},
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
