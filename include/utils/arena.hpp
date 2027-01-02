#pragma once

#include "utils/arena/arena.h"

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>
#include <utility>

namespace SA {

// Stable project interface over the arena implementation in arena.h.
class Arena {
public:
  explicit Arena(std::size_t initialSize = 8 * 1024 * 1024,
                 std::uint8_t flags = 0)
      : implementation_(initialSize, flags) {}

  Arena(const Arena &) = delete;
  Arena &operator=(const Arena &) = delete;
  Arena(Arena &&) = delete;
  Arena &operator=(Arena &&) = delete;

  template <typename T, typename... Args> T *make(Args &&...args) {
    T *result = implementation_.template alloc<T>(std::forward<Args>(args)...);
    if (!result)
      throw std::bad_alloc();
    return result;
  }

  template <typename T, std::size_t Count> T *array() {
    T *result = implementation_.template alloc<T, Count>();
    if (!result)
      throw std::bad_alloc();
    return result;
  }

  template <typename T, typename Adjacent, typename... Args>
  std::pair<T *, Adjacent *> makeAdjacent(Args &&...args) {
    using Pair = AdjacentObject<T, Adjacent>;
    Pair *pair = implementation_.template alloc<Pair>(
        std::forward<Args>(args)...);
    if (!pair)
      throw std::bad_alloc();
    return {&pair->object, &pair->adjacent};
  }

  void *allocate(std::size_t bytes,
                 std::size_t alignment = ARENA_DEFAULT_ALIGNMENT) {
    return implementation_.alloc_raw(bytes, alignment);
  }

  void reset() { implementation_.reset(); }
  std::size_t size() const { return implementation_.size(); }

private:
  template <typename T, typename Adjacent> struct AdjacentObject {
    T object;
    Adjacent adjacent;

    template <typename... Args>
    explicit AdjacentObject(Args &&...args)
        : object(std::forward<Args>(args)..., &adjacent), adjacent() {}
  };

  arena::Arena implementation_;
};

inline Arena *&activeArenaStorage() {
  static thread_local Arena *active = nullptr;
  return active;
}

inline Arena &currentArena() {
  static thread_local Arena fallback;
  return activeArenaStorage() ? *activeArenaStorage() : fallback;
}

class ArenaScope {
public:
  explicit ArenaScope(Arena &arena) : previous_(activeArenaStorage()) {
    activeArenaStorage() = &arena;
  }
  ArenaScope(const ArenaScope &) = delete;
  ArenaScope &operator=(const ArenaScope &) = delete;
  ~ArenaScope() { activeArenaStorage() = previous_; }

private:
  Arena *previous_;
};

template <typename T> using ArenaAllocator = arena::ArenaAllocator<T>;

} // namespace SA
