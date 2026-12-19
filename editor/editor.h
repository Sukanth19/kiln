#pragma once
#include "app.h"
#include "document.h"
#include "game_type.h"
#include "pictures.h"
#include "player.h"
#include "project.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct ImVec2;

/// The editor: a project list, and for an open project the viewport, scene
/// tree, inspector, files and console.
class Editor : public kiln::Client {
public:
    /// Opens `project` right away if it is not null.
    Editor(kiln::App& app, std::string projectsFolder, const kiln::Project* project);
    ~Editor() override;
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    void event(kiln::App& app, const SDL_Event& event) override;
    void frame(kiln::App& app, float dt) override;
    bool mayClose(kiln::App& app) override;
    void mouseLost(kiln::App& app) override;
    /// Runs a project in the whole window. Leaving it leads to the project list.
    void run(const kiln::Project& project);

    struct LogLine {
        bool error;
        std::string text;
    };

private:
    enum class Tool { Move, Rotate, Scale };

    /// Everything that belongs to the open project.
    struct Session {
        kiln::Project project;
        const GameType* type;
        kiln::Assets assets;
        std::vector<kiln::Kind> kinds;
        std::string scene;
        Document document;
        std::unique_ptr<kiln::Level> level;  // built from the document
        Document::Entities levelSource;
        unsigned levelRevision = 0;
        std::string script, scriptText, scriptSaved;  // the open script
        std::unique_ptr<kiln::Stage> stage;           // set while playing

        Session(kiln::Project p, const GameType* t, kiln::Renderer& r)
            : project(std::move(p)), type(t), assets(project.folder, r) {}
    };

    // editor.cpp
    void openProject(const kiln::Project& project);
    void openScene(const std::string& name);
    void refreshProjects();
    void rebuildLevel();
    bool save();
    bool unsaved() const;
    void openScript(const std::string& name);
    void play(bool bot);
    void stop();
    void setEngaged(bool on);
    /// Runs the action, after asking if there is unsaved work.
    void guarded(std::function<void()> action);
    /// Runs it and logs what it throws.
    bool attempt(const std::function<void()>& action);
    void addEntity(const std::string& kind);
    const kiln::Kind* findKind(const std::string& name) const;

    // panels.cpp
    void hub();
    /// One project in the list. Does nothing else until it returns.
    void projectCard(const kiln::Project& project, float width);
    void newProjectDialog();
    void projectDialogs();
    void menuBar();
    void shortcuts();
    void dockspace();
    void sceneTree();
    void inspector();
    void files();
    void console();
    void scriptPanel();
    void dialogs();
    /// True once a new, valid name was entered. It is in newName_ then.
    bool nameDialog(const char* title, bool& ask, const std::vector<std::string>& taken);
    void addMenu();
    void fieldEditor(const kiln::Field& field);

    // viewport.cpp
    void viewport(float dt);
    void toolbar();
    void flyCamera(float dt);
    void drawLevel(int width, int height);
    void gizmo(ImVec2 origin, ImVec2 size, bool hovered);
    int pick(kiln::Vec3 from, kiln::Vec3 direction) const;
    void frameSelection();
    kiln::Vec3 boundsOf(int index) const;
    kiln::Quat rotationOf(int index) const;
    kiln::Vec3 cameraForward() const;
    kiln::Camera camera() const;

    kiln::App& app_;
    std::string projectsFolder_;
    std::vector<kiln::Project> projects_;
    Pictures pictures_;
    std::function<void()> chosen_;    // what was clicked in the project list
    kiln::Project target_;            // of the rename and delete dialogs
    std::unique_ptr<Session> session_;
    std::unique_ptr<Player> player_;  // a project running in the whole window

    // dialogs
    std::function<void()> pending_;  // waits for the unsaved work question
    bool askUnsaved_ = false, askScene_ = false, askScript_ = false, showKeys_ = false;
    bool askProject_ = false, askRename_ = false, askDelete_ = false;
    bool typeAgain_ = false;  // a name was refused, so its text box gets the focus back
    std::string newProject_, newName_, dialogError_, treeFilter_;
    int newProjectType_ = 0;

    // viewport
    Tool tool_ = Tool::Move;
    bool snap_ = true, showColliders_ = false, showGrid_ = true;
    bool paused_ = false, engaged_ = false, flying_ = false;
    kiln::Vec3 eye_{8, 8, 12};
    float yaw_ = 0.5f, pitch_ = -0.5f, flySpeed_ = 10;
    int dragAxis_ = -1;
    float dragStart_ = 0;
    kiln::Vec3 dragMouse_, dragTangent_;  // rotating: where it began, pixels per radian
    kiln::EntityDesc dragOriginal_;

    [[maybe_unused]] bool warned_ = false;
    bool resetLayout_ = false, scrollTree_ = false, showScript_ = false;
    int showFiles_ = 0;  // frames until the files tab comes to the front
    std::string layoutFile_;
    void* codeFont_ = nullptr;  // ImFont
};
