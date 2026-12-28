// SPDX-License-Identifier: AGPL-3.0-or-later
#include "heap.h"
#include "region.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
namespace ocg::lua_clone {
namespace {
/** Bytes compared at once: a cache line. */
constexpr std::size_t stride = 64;
/**
 * Adds to a snapshot the runs of a heap's bytes that differ from the snapshot's full copy. Two runs closer than a
 * run's own record are kept as one: the bytes between them take less than another record.
 */
void differ(const unsigned char *now, std::size_t extent, HeapSnapshot &snapshot) {
    const auto &full = *snapshot.full;
    const auto shared = std::min(extent, full.size());
    auto add = [&](std::size_t from, std::size_t to) {
        if (!snapshot.differences.empty()) {
            auto &last = snapshot.differences.back();
            const auto end = static_cast<std::size_t>(last.offset) + last.size;
            if (from - end < sizeof(HeapDifference)) {
                snapshot.bytes.insert(snapshot.bytes.end(), now + end, now + to);
                last.size = static_cast<std::uint32_t>(to - last.offset);
                return;
            }
        }
        snapshot.differences.push_back(
            {static_cast<std::uint32_t>(from), static_cast<std::uint32_t>(to - from)});
        snapshot.bytes.insert(snapshot.bytes.end(), now + from, now + to);
    };
    for (std::size_t at = 0; at < shared; at += stride) {
        const auto end = std::min(shared, at + stride);
        if (std::memcmp(now + at, full.data() + at, end - at) == 0)
            continue;
        for (auto from = at; from < end;) {
            if (now[from] == full[from]) {
                ++from;
                continue;
            }
            auto to = from + 1;
            while (to < end && now[to] != full[to])
                ++to;
            add(from, to);
            from = to;
        }
    }
    if (extent > shared)
        add(shared, extent);
}
} // namespace
Heap::Heap(std::size_t capacity) : capacity_(capacity) {
}
Heap::~Heap() = default;
void *Heap::allocate(void *opaque, void *previous, std::size_t old_size, std::size_t size) noexcept {
    auto &heap = *static_cast<Heap *>(opaque);
    try {
        if (size == 0) {
            if (previous) {
                heap.region_->release(previous, old_size);
                ++heap.releases;
            }
            return nullptr;
        }
        if (heap.allocations >= heap.fail_after)
            return nullptr;
        if (!heap.region_)
            heap.region_ = std::make_unique<Region>(heap.capacity_);
        auto *result = heap.region_->resize(previous, old_size, size);
        ++heap.allocations;
        if (previous)
            ++heap.releases;
        return result;
    } catch (...) {
        return nullptr;
    }
}
void Heap::release_all() noexcept {
    region_.reset();
    full_.reset();
    rented_ = 0;
}
void Heap::copy(const Heap &source) {
    if (!source.region_)
        throw std::logic_error("cannot copy an empty Lua heap");
    region_ = std::make_unique<Region>(*source.region_);
    allocations = source.allocations;
    releases = source.releases;
}
std::pair<std::uintptr_t, std::size_t> Heap::extent() const noexcept {
    return region_ ? std::make_pair(region_->base(), region_->extent())
                   : std::make_pair(std::uintptr_t{}, std::size_t{});
}
bool Heap::empty() const noexcept {
    return !region_ || region_->empty();
}
std::vector<std::pair<std::uintptr_t, std::size_t>> Heap::blocks() const {
    return region_ ? region_->blocks() : std::vector<std::pair<std::uintptr_t, std::size_t>>{};
}
HeapSnapshot Heap::snapshot() {
    if (!region_)
        throw std::logic_error("cannot capture an empty Lua heap");
    const auto *now = reinterpret_cast<const unsigned char *>(region_->base());
    const auto extent = region_->extent();
    if (extent > std::numeric_limits<std::uint32_t>::max())
        throw std::length_error("Lua heap is too large to snapshot");
    if (full_ && rented_ < full_->size()) {
        HeapSnapshot result{full_, {}, {}, extent, allocations, releases};
        differ(now, extent, result);
        if (result.held() < extent) {
            rented_ += result.held();
            return result;
        }
    }
    full_ = std::make_shared<const std::vector<unsigned char>>(now, now + extent);
    rented_ = 0;
    return {full_, {}, {}, extent, allocations, releases};
}
void Heap::restore(const HeapSnapshot &snapshot) {
    if (!region_)
        throw std::logic_error("Lua checkpoint owner was released");
    if (!snapshot.full)
        throw std::invalid_argument("invalid Lua checkpoint region");
    region_->restore(*snapshot.full, snapshot.extent);
    auto *now = reinterpret_cast<unsigned char *>(region_->base());
    const auto *bytes = snapshot.bytes.data();
    for (const auto &run : snapshot.differences) {
        std::memcpy(now + run.offset, bytes, run.size);
        bytes += run.size;
    }
    allocations = snapshot.allocations;
    releases = snapshot.releases;
}
std::uint64_t Heap::fingerprint() const {
    std::uint64_t result = 1469598103934665603ULL;
    for (auto [address, size] : blocks()) {
        result ^= address;
        result *= 1099511628211ULL;
        for (std::size_t i = 0; i < size; ++i) {
            result ^= reinterpret_cast<const unsigned char *>(address)[i];
            result *= 1099511628211ULL;
        }
    }
    return result;
}
} // namespace ocg::lua_clone
