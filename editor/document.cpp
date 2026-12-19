#include "document.h"

using namespace kiln;

namespace {
constexpr size_t kMaxUndo = 200;
}

void Document::open(const std::string& path) {
    Entities fresh = loadScene(path);
    *this = Document{};
    path_ = path;
    entities_ = saved_ = std::move(fresh);
    revision_ = 1;
}

void Document::save() {
    endEdit();
    saveScene(path_, entities_);
    saved_ = entities_;
}

void Document::changed() {
    ++revision_;
    if (selected_ >= int(entities_.size())) selected_ = -1;
}

void Document::push() {
    endEdit();
    selectedBefore_ = selected_;
    undo_.push_back(entities_);
    if (undo_.size() > kMaxUndo) undo_.erase(undo_.begin());
    redo_.clear();
}

void Document::select(int index) {
    endEdit();
    selected_ = index >= 0 && index < int(entities_.size()) ? index : -1;
}

const EntityDesc* Document::selection() const { return selected_ < 0 ? nullptr : &entities_[size_t(selected_)]; }

void Document::beginEdit() {
    if (editing_) return;
    before_ = entities_;
    selectedBefore_ = selected_;
    editing_ = true;
}

EntityDesc* Document::edit() {
    if (selected_ < 0) return nullptr;
    beginEdit();
    changed();
    return &entities_[size_t(selected_)];
}

void Document::endEdit() {
    if (!editing_) return;
    editing_ = false;
    if (before_ == entities_) return;
    undo_.push_back(std::move(before_));
    if (undo_.size() > kMaxUndo) undo_.erase(undo_.begin());
    redo_.clear();
}

void Document::add(EntityDesc d) {
    push();
    entities_.push_back(std::move(d));
    selected_ = int(entities_.size()) - 1;
    changed();
}

void Document::duplicate() {
    if (selected_ < 0) return;
    push();
    EntityDesc copy = entities_[size_t(selected_)];
    copy.comment.clear();
    copy.note.clear();
    copy.position.x += 1;
    ++selected_;
    entities_.insert(entities_.begin() + selected_, std::move(copy));
    changed();
}

void Document::removeSelected() {
    if (selected_ < 0) return;
    push();
    entities_.erase(entities_.begin() + selected_);
    selected_ = -1;
    changed();
}

void Document::undo() {
    endEdit();
    if (undo_.empty()) return;
    redo_.push_back(std::move(entities_));
    entities_ = std::move(undo_.back());
    undo_.pop_back();
    changed();
}

void Document::redo() {
    endEdit();
    if (redo_.empty()) return;
    undo_.push_back(std::move(entities_));
    entities_ = std::move(redo_.back());
    redo_.pop_back();
    changed();
}

void Document::reject(const Entities& good) {
    editing_ = false;
    entities_ = good;
    selected_ = selectedBefore_;
    if (!undo_.empty() && undo_.back() == good) undo_.pop_back();
    changed();
}
