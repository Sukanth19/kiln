#include "document.h"
#include <algorithm>
#include <map>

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
    std::erase_if(selected_, [&](int i) { return i >= int(entities_.size()); });
}

void Document::push() {
    endEdit();
    selectedBefore_ = selected_;
    remember(entities_);
}

void Document::remember(Entities entities) {
    undo_.push_back({std::move(entities), selectedBefore_});
    if (undo_.size() > kMaxUndo) undo_.erase(undo_.begin());
    redo_.clear();
}

void Document::select(std::vector<int> indices) {
    endEdit();
    std::erase_if(indices, [&](int i) { return i < 0 || i >= int(entities_.size()); });
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    selected_ = std::move(indices);
}

void Document::toggle(const std::vector<int>& indices) {
    std::vector<int> next = selected_;
    if (std::all_of(indices.begin(), indices.end(), [&](int i) { return isSelected(i); }))
        std::erase_if(next, [&](int i) { return std::find(indices.begin(), indices.end(), i) != indices.end(); });
    else
        next.insert(next.end(), indices.begin(), indices.end());
    select(std::move(next));
}

bool Document::isSelected(int index) const { return std::binary_search(selected_.begin(), selected_.end(), index); }

const EntityDesc* Document::selection() const { return selected_.size() == 1 ? &entities_[size_t(selected_[0])] : nullptr; }

Document::Entities Document::selectedEntities() const {
    Entities out;
    for (int i : selected_) out.push_back(entities_[size_t(i)]);
    return out;
}

Vec3 Document::pivot() const {
    Vec3 sum;
    for (int i : selected_) sum += entities_[size_t(i)].position;
    return selected_.empty() ? sum : sum * (1 / float(selected_.size()));
}

std::vector<int> Document::groupOf(int index) const {
    if (index < 0 || index >= int(entities_.size())) return {};
    const std::string* group = entities_[size_t(index)].find("group");
    if (!group) return {index};
    std::vector<int> out;
    for (int i = 0; i < int(entities_.size()); ++i)
        if (const std::string* g = entities_[size_t(i)].find("group"); g && *g == *group) out.push_back(i);
    return out;
}

std::string Document::selectedGroup() const {
    if (selected_.empty()) return "";
    const std::string* group = entities_[size_t(selected_[0])].find("group");
    return group && groupOf(selected_[0]) == selected_ ? *group : "";
}

std::string Document::freeGroup(const std::string& wish) const {
    // tower-2 becomes tower-3 and not tower-2-2
    std::string base = wish;
    if (const size_t dash = base.find_last_of('-'); dash != std::string::npos && dash > 0 && dash + 1 < base.size() &&
                                                    base.find_first_not_of("0123456789", dash + 1) == std::string::npos)
        base.resize(dash);
    auto taken = [&](const std::string& name) {
        return std::any_of(entities_.begin(), entities_.end(), [&](const EntityDesc& d) {
            const std::string* g = d.find("group");
            return g && *g == name;
        });
    };
    std::string name = wish;
    for (int i = 2; taken(name); ++i) name = base + "-" + std::to_string(i);
    return name;
}

void Document::beginEdit() {
    if (editing_) return;
    before_ = entities_;
    selectedBefore_ = selected_;
    editing_ = true;
}

EntityDesc* Document::edit() {
    if (selected_.size() != 1) return nullptr;
    beginEdit();
    changed();
    return &entities_[size_t(selected_[0])];
}

void Document::editAll(const Entities& next) {
    if (next.size() != selected_.size()) return;
    beginEdit();
    for (size_t i = 0; i < next.size(); ++i) entities_[size_t(selected_[i])] = next[i];
    changed();
}

void Document::endEdit() {
    if (!editing_) return;
    editing_ = false;
    if (before_ == entities_) return;
    remember(std::move(before_));
}

void Document::add(EntityDesc d) {
    push();
    entities_.push_back(std::move(d));
    selected_ = {int(entities_.size()) - 1};
    changed();
}

void Document::duplicate() {
    if (selected_.empty()) return;
    Entities copies = selectedEntities();
    // A copy of a whole group is a group of its own. A copy of only some of
    // its members stays in it.
    std::map<std::string, std::string> renamed;
    for (int i : selected_)
        if (const std::string* g = entities_[size_t(i)].find("group"); g && !renamed.contains(*g)) {
            const std::vector<int> all = groupOf(i);
            const bool whole = std::all_of(all.begin(), all.end(), [&](int k) { return isSelected(k); });
            renamed[*g] = whole ? freeGroup(*g) : *g;
        }
    for (EntityDesc& d : copies) {
        d.comment.clear();
        d.note.clear();
        d.position.x += 1;
        if (const std::string* g = d.find("group")) d.set("group", renamed[*g]);
    }
    push();
    const int at = selected_.back() + 1, count = int(copies.size());
    entities_.insert(entities_.begin() + at, copies.begin(), copies.end());
    selected_.clear();
    for (int i = 0; i < count; ++i) selected_.push_back(at + i);
    changed();
}

void Document::removeSelected() { replaceSelected({}); }

void Document::replaceSelected(Entities with) {
    if (selected_.empty()) return;
    push();
    const int at = selected_[0], count = int(with.size());
    for (size_t i = selected_.size(); i-- > 0;) entities_.erase(entities_.begin() + selected_[i]);
    entities_.insert(entities_.begin() + at, with.begin(), with.end());
    selected_.clear();
    for (int i = 0; i < count; ++i) selected_.push_back(at + i);
    changed();
}

void Document::group() {
    if (selected_.size() < 2 || !selectedGroup().empty()) return;
    const std::string name = freeGroup("group");
    push();
    for (int i : selected_) entities_[size_t(i)].set("group", name);
    changed();
}

void Document::ungroup() {
    if (std::none_of(selected_.begin(), selected_.end(), [&](int i) { return entities_[size_t(i)].has("group"); })) return;
    push();
    for (int i : selected_) entities_[size_t(i)].erase("group");
    changed();
}

void Document::undo() {
    endEdit();
    if (undo_.empty()) return;
    redo_.push_back({std::move(entities_), std::move(selected_)});
    entities_ = std::move(undo_.back().entities);
    selected_ = std::move(undo_.back().selected);
    undo_.pop_back();
    changed();
}

void Document::redo() {
    endEdit();
    if (redo_.empty()) return;
    undo_.push_back({std::move(entities_), std::move(selected_)});
    entities_ = std::move(redo_.back().entities);
    selected_ = std::move(redo_.back().selected);
    redo_.pop_back();
    changed();
}

void Document::reject(const Entities& good) {
    editing_ = false;
    entities_ = good;
    selected_ = selectedBefore_;
    if (!undo_.empty() && undo_.back().entities == good) undo_.pop_back();
    changed();
}
