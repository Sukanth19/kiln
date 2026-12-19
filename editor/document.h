#pragma once
#include "scene_file.h"
#include <string>
#include <vector>

/// The scene being edited: its entities, the selection and undo. No ui in here.
/// Entities with the same `group` key belong together.
class Document {
public:
    using Entities = std::vector<kiln::EntityDesc>;

    /// Both throw std::runtime_error.
    void open(const std::string& path);
    void save();

    const Entities& entities() const { return entities_; }
    bool dirty() const { return entities_ != saved_; }

    /// Indices of everything that is selected, in order.
    const std::vector<int>& selected() const { return selected_; }
    bool isSelected(int index) const;
    /// The entity, if exactly one is selected.
    const kiln::EntityDesc* selection() const;
    /// Copies of all selected ones.
    Entities selectedEntities() const;
    /// The middle of the selection.
    kiln::Vec3 pivot() const;
    void select(std::vector<int> indices);
    /// Takes them away if all are selected, adds them if not.
    void toggle(const std::vector<int>& indices);

    /// Everything in the group of this entity, or only itself.
    std::vector<int> groupOf(int index) const;
    /// The name, if the selection is exactly one whole group.
    std::string selectedGroup() const;
    /// A name that no group has yet.
    std::string freeGroup(const std::string& wish) const;

    /// Change the selection between beginEdit and endEdit. However many
    /// changes there are in between, they are undone as one.
    void beginEdit();
    kiln::EntityDesc* edit();  // null unless one is selected
    void editAll(const Entities& next);  // one for each selected
    void endEdit();
    bool editing() const { return editing_; }

    void add(kiln::EntityDesc d);  // selects it
    void duplicate();
    void removeSelected();
    /// Puts these where the first selected one was, and selects them.
    void replaceSelected(Entities with);
    void group();
    void ungroup();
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
    struct Step {
        Entities entities;
        std::vector<int> selected;
    };
    void remember(Entities entities);
    std::vector<Step> undo_, redo_;
    std::vector<int> selected_, selectedBefore_;
    bool editing_ = false;
    unsigned revision_ = 0;
};
