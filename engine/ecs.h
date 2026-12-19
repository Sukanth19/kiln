#pragma once
#include <cassert>
#include <cstdint>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace kiln {

/// An index plus a generation. Destroying an entity bumps the generation of
/// its slot, so old handles are detected instead of pointing at a new entity.
struct Entity {
    uint32_t index = UINT32_MAX;
    uint32_t generation = 0;
    bool operator==(const Entity&) const = default;
};

/// Sparse set: `sparse` maps entity index -> position in the packed arrays.
/// Components of one type sit next to each other in memory, and add, remove
/// and lookup are all O(1).
class PoolBase {
public:
    virtual ~PoolBase() = default;
    virtual void remove(uint32_t index) = 0;
    bool has(uint32_t index) const { return index < sparse_.size() && sparse_[index] != kNone; }
    const std::vector<Entity>& entities() const { return dense_; }

protected:
    static constexpr uint32_t kNone = UINT32_MAX;
    std::vector<uint32_t> sparse_;
    std::vector<Entity> dense_;
};

template <class T>
class Pool final : public PoolBase {
public:
    T& add(Entity e, T value) {
        if (has(e.index)) return get(e.index) = std::move(value);
        if (e.index >= sparse_.size()) sparse_.resize(e.index + 1, kNone);
        sparse_[e.index] = static_cast<uint32_t>(dense_.size());
        dense_.push_back(e);
        data_.push_back(std::move(value));
        return data_.back();
    }
    T& get(uint32_t index) { return data_[sparse_[index]]; }
    void remove(uint32_t index) override {
        if (!has(index)) return;
        uint32_t hole = sparse_[index], last = static_cast<uint32_t>(dense_.size() - 1);
        if (hole != last) {  // keep the arrays packed: move the last one into the hole
            dense_[hole] = dense_[last];
            data_[hole] = std::move(data_[last]);
            sparse_[dense_[hole].index] = hole;
        }
        dense_.pop_back();
        data_.pop_back();
        sparse_[index] = kNone;
    }

private:
    std::vector<T> data_;
};

class Registry {
public:
    Entity create() {
        ++alive_;
        if (!free_.empty()) {
            uint32_t i = free_.back();
            free_.pop_back();
            return {i, generations_[i]};
        }
        generations_.push_back(0);
        return {static_cast<uint32_t>(generations_.size() - 1), 0};
    }

    void destroy(Entity e) {
        if (!alive(e)) return;
        for (auto& p : pools_)
            if (p) p->remove(e.index);
        ++generations_[e.index];
        free_.push_back(e.index);
        --alive_;
    }

    bool alive(Entity e) const {
        return e.index < generations_.size() && generations_[e.index] == e.generation;
    }
    size_t count() const { return alive_; }

    /// References stay valid until the next add or remove of the same type.
    template <class T>
    T& add(Entity e, T value = {}) {
        assert(alive(e));
        return pool<T>().add(e, std::move(value));
    }
    template <class T>
    void remove(Entity e) {
        if (alive(e)) pool<T>().remove(e.index);
    }
    template <class T>
    bool has(Entity e) {
        return alive(e) && pool<T>().has(e.index);
    }
    template <class T>
    T& get(Entity e) {
        assert(has<T>(e));
        return pool<T>().get(e.index);
    }
    template <class T>
    T* tryGet(Entity e) {
        return has<T>(e) ? &pool<T>().get(e.index) : nullptr;
    }

    /// Calls fn(Entity, Ts&...) for every entity that has all of Ts. Walks the
    /// smallest pool. Destroying the entity being visited is fine; do not add
    /// components or destroy other entities from inside fn.
    template <class... Ts, class Fn>
    void each(Fn&& fn) {
        std::tuple<Pool<Ts>&...> pools{pool<Ts>()...};
        const PoolBase* smallest = nullptr;
        ((smallest = !smallest || std::get<Pool<Ts>&>(pools).entities().size() < smallest->entities().size()
                         ? &std::get<Pool<Ts>&>(pools) : smallest), ...);
        // Backwards: removal moves the last element, which was already visited.
        for (size_t i = smallest->entities().size(); i-- > 0;) {
            Entity e = smallest->entities()[i];
            if ((std::get<Pool<Ts>&>(pools).has(e.index) && ...))
                fn(e, std::get<Pool<Ts>&>(pools).get(e.index)...);
        }
    }

private:
    static size_t nextTypeId() {
        static size_t next = 0;
        return next++;
    }
    template <class T>
    static size_t typeId() {
        static const size_t id = nextTypeId();
        return id;
    }
    template <class T>
    Pool<T>& pool() {
        size_t id = typeId<T>();
        if (id >= pools_.size()) pools_.resize(id + 1);
        if (!pools_[id]) pools_[id] = std::make_unique<Pool<T>>();
        return static_cast<Pool<T>&>(*pools_[id]);
    }

    std::vector<std::unique_ptr<PoolBase>> pools_;
    std::vector<uint32_t> generations_;
    std::vector<uint32_t> free_;
    size_t alive_ = 0;
};

}  // namespace kiln
