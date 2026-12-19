#pragma once
#include "scene_file.h"
#include <string>
#include <vector>

/// The scene being edited: its entities, the selection and undo. No ui in here.
class Document {
public:
    using Entities = std::vector<kiln::EntityDesc>;

    /// Both throw std::runtime_error.
    void open(const std::string& path);
    void save();

    const Entities& entities() const { return entities_; }
    bool dirty() const { return entities_ != saved_; }
    int selected() const { return selected_; }
    void select(int index);
    const kiln::EntityDesc* selection() const;

    /// Change the selected entity between beginEdit and endEdit. However many
    /// changes there are in between, they are undone as one.
    void beginEdit();
    kiln::EntityDesc* edit();
    void endEdit();
    bool editing() const { return editing_; }

    void add(kiln::EntityDesc d);  // selects it
    void duplicate();
    void removeSelected();
    void undo();
    void redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }

    /// Goes up with every change, so others know when to rebuild.
    unsigned revision() const { return revision_; }
    /// Drops the latest change as if it never happened.
    void reject(const Entities& good);

private:
    void changed();
    void push();
    std::string path_;
    Entities entities_, saved_, before_;
    std::vector<Entities> undo_, redo_;
    int selected_ = -1, selectedBefore_ = -1;
    bool editing_ = false;
    unsigned revision_ = 0;
};
