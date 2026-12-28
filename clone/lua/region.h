// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "../memory/buffer.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>
namespace ocg::lua_clone {
/**
 * One Lua state's memory: blocks of set sizes in one mapping. Lua gives a block back with its size, so no block needs
 * a header. What the allocator knows lies in the mapping too, as offsets, so a copy byte for byte is a working heap.
 */
class Region {
  public:
    explicit Region(std::size_t capacity);
    Region(const Region &source);
    Region &operator=(const Region &) = delete;
    void *allocate(std::size_t size) {
        const auto kind = kind_of(size);
        if (!state_->free[kind])
            carve(kind);
        auto *block = at<Free>(state_->free[kind]);
        state_->free[kind] = block->next;
        ++state_->live;
        return block;
    }
    /** Takes back a block, given the size it was asked for with. */
    void release(void *block, std::size_t size) noexcept {
        give(block, kind_of(size));
        --state_->live;
    }
    void *resize(void *block, std::size_t old, std::size_t size);
    /** Returns where every block in use is and how much it holds, which can be more than was asked for. */
    std::vector<std::pair<std::uintptr_t, std::size_t>> blocks() const;
    /** Makes the region span so many bytes, the first of them those of a full copy of it. */
    void restore(const std::vector<unsigned char> &full, std::size_t extent);
    bool empty() const noexcept {
        return state_->live == 0;
    }
    std::uintptr_t base() const noexcept {
        return reinterpret_cast<std::uintptr_t>(buffer_.data());
    }
    std::size_t extent() const noexcept {
        return state_->extent;
    }

  private:
    static constexpr std::size_t grain = 16;
    /** Up to this size there is a kind of block for every multiple of the grain, above it four for every doubling. */
    static constexpr std::size_t small = 64 * grain;
    static constexpr std::size_t kinds = 65 + 4 * 22;
    struct Free {
        std::uint32_t next;
    };
    /** Blocks of one kind, one after another, behind this. */
    struct alignas(grain) Run {
        std::uint32_t previous, kind, count;
    };
    struct alignas(grain) State {
        std::array<std::uint32_t, kinds> free;
        std::uint32_t runs, top, extent, live;
    };
    static std::size_t kind_of(std::size_t size) noexcept;
    static std::size_t size_of(std::size_t kind) noexcept;
    template <class T> T *at(std::size_t offset) const noexcept {
        return reinterpret_cast<T *>(static_cast<unsigned char *>(buffer_.data()) + offset);
    }
    void give(void *block, std::size_t kind) noexcept {
        static_cast<Free *>(block)->next = state_->free[kind];
        state_->free[kind] = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(block) - base());
    }
    void carve(std::size_t kind);
    ocg::memory::Buffer buffer_;
    State *state_;
};
inline std::size_t Region::kind_of(std::size_t size) noexcept {
    if (size <= small)
        return (size + grain - 1) / grain;
    std::size_t kind = 65, half = small;
    for (; size > 2 * half; half *= 2)
        kind += 4;
    return kind + (size - half - 1) / (half / 4);
}
inline std::size_t Region::size_of(std::size_t kind) noexcept {
    if (kind <= 64)
        return kind * grain;
    const auto half = small << ((kind - 65) / 4);
    return half + half / 4 * ((kind - 65) % 4 + 1);
}
} // namespace ocg::lua_clone
