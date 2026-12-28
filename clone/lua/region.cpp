// SPDX-License-Identifier: AGPL-3.0-or-later
#include "region.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
namespace ocg::lua_clone {
namespace {
/** How much the region grows by at least. */
constexpr std::size_t quantum = 64u * 1024u;
/** What a run of small blocks takes at most. */
constexpr std::size_t stretch = 4096;
} // namespace
Region::Region(std::size_t capacity) : buffer_(capacity), state_(static_cast<State *>(buffer_.data())) {
    if (capacity < quantum || capacity > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("a Lua heap holds from 64 KiB to 4 GiB");
    buffer_.commit(quantum);
    ::new (static_cast<void *>(state_)) State{};
    state_->extent = quantum;
    state_->top = sizeof(State);
}
Region::Region(const Region &source)
    : buffer_(source.buffer_.capacity()), state_(static_cast<State *>(buffer_.data())) {
    const auto size = source.extent();
    buffer_.commit(size);
    std::memcpy(buffer_.data(), source.buffer_.data(), size);
}
void Region::carve(std::size_t kind) {
    const auto each = size_of(kind);
    const auto count = std::max<std::size_t>(1, (stretch - sizeof(Run)) / each);
    const auto start = state_->top + sizeof(Run);
    const auto top = start + count * each;
    if (top > buffer_.capacity())
        throw std::bad_alloc();
    if (top > state_->extent) {
        const auto extent = std::min(buffer_.capacity(), (top + quantum - 1) / quantum * quantum);
        buffer_.commit(extent);
        state_->extent = static_cast<std::uint32_t>(extent);
    }
    ::new (at<void>(state_->top))
        Run{state_->runs, static_cast<std::uint32_t>(kind), static_cast<std::uint32_t>(count)};
    state_->runs = state_->top;
    state_->top = static_cast<std::uint32_t>(top);
    // Last to first, so the blocks are handed out in the order they lie in.
    for (auto block = count; block-- > 0;)
        give(at<void>(start + block * each), kind);
}
void *Region::resize(void *block, std::size_t old, std::size_t size) {
    if (!block)
        return allocate(size);
    if (kind_of(old) == kind_of(size))
        return block;
    auto *next = allocate(size);
    std::memcpy(next, block, std::min(old, size));
    release(block, old);
    return next;
}
std::vector<std::pair<std::uintptr_t, std::size_t>> Region::blocks() const {
    std::vector<std::uint32_t> unused;
    for (auto next : state_->free)
        for (; next; next = at<Free>(next)->next)
            unused.push_back(next);
    std::sort(unused.begin(), unused.end());
    std::vector<std::pair<std::uintptr_t, std::size_t>> result;
    result.reserve(state_->live);
    for (auto next = state_->runs; next; next = at<Run>(next)->previous) {
        const auto &run = *at<Run>(next);
        const auto each = size_of(run.kind);
        for (std::size_t block = 0; block < run.count; ++block) {
            const auto offset = next + sizeof(Run) + block * each;
            if (!std::binary_search(unused.begin(), unused.end(), offset))
                result.emplace_back(base() + offset, each);
        }
    }
    if (result.size() != state_->live)
        throw std::logic_error("inconsistent Lua allocation census");
    std::sort(result.begin(), result.end());
    return result;
}
void Region::restore(const std::vector<unsigned char> &full, std::size_t extent) {
    if (full.empty() || extent == 0 || extent > buffer_.capacity())
        throw std::invalid_argument("invalid Lua checkpoint region");
    buffer_.commit(extent);
    std::memcpy(buffer_.data(), full.data(), std::min(full.size(), extent));
}
} // namespace ocg::lua_clone
