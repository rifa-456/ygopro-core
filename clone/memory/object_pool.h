// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <limits>
#include <vector>
namespace ocg::memory {
enum class ObjectKind : std::size_t { Card, Effect, Group, Field };
class ObjectPool {
  public:
    std::size_t requests{};
    std::size_t fail_after = std::numeric_limits<std::size_t>::max();
    ObjectPool() = default;
    ~ObjectPool();
    ObjectPool(const ObjectPool &) = delete;
    ObjectPool &operator=(const ObjectPool &) = delete;
    void *acquire(std::size_t size, ObjectKind kind);
    /**
     * Forgets which blocks are free, when every object of the pool was released: from here to the next call of
     * settle a block is given out only where it is asked for (acquire_at).
     */
    void rewind() noexcept;
    /** Gives out the block an object of the pool once had, for one of the same kind to be built where that one was. */
    void *acquire_at(void *pointer, ObjectKind kind);
    /** Makes free every block not given out since the last call of rewind. */
    void settle() noexcept;
    static void *allocate(std::size_t size);
    static void release(void *pointer) noexcept;

  private:
    struct alignas(std::max_align_t) Block {
        ObjectPool *owner;
        Block *next;
        ObjectKind kind;
        /** Whether the block was given out since the last call of rewind. */
        bool placed;
    };
    std::array<Block *, 4> free_{};
    std::vector<Block *> blocks_;
};
} // namespace ocg::memory
