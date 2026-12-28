// SPDX-License-Identifier: AGPL-3.0-or-later
#include "buffer.h"
#include <array>
#include <mutex>
#include <new>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#endif
namespace ocg::memory {
namespace {
/** The mappings of the last buffers to go. A duel often starts as another ends, and takes its pages over from it. */
struct Spare {
    struct Mapping {
        void *data;
        std::size_t capacity, committed;
    };
    static constexpr std::size_t largest = 8u * 1024u * 1024u;
    std::mutex mutex;
    std::array<Mapping, 8> mappings;
    std::size_t count{};
};
Spare &spare() {
    // Never destroyed, since a duel may be closed while the process ends.
    static auto *value = new Spare;
    return *value;
}
} // namespace
Buffer::Buffer(std::size_t capacity) : capacity_(capacity) {
    {
        auto &kept = spare();
        const std::scoped_lock lock(kept.mutex);
        if (kept.count && kept.mappings[kept.count - 1].capacity == capacity) {
            const auto &last = kept.mappings[--kept.count];
            data_ = last.data;
            committed_ = last.committed;
            return;
        }
    }
#if defined(_WIN32)
    data_ = VirtualAlloc(nullptr, capacity, MEM_RESERVE, PAGE_NOACCESS);
    if (!data_)
        throw std::bad_alloc();
#else
    // Only the pages the heap touches use memory, so the reservation must not count against the commit limit
    // either: with strict overcommit a 256 MiB reservation per duel would fail after a few duels.
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#if defined(MAP_NORESERVE)
    flags |= MAP_NORESERVE;
#endif
    data_ = mmap(nullptr, capacity, PROT_READ | PROT_WRITE, flags, -1, 0);
    if (data_ == MAP_FAILED) {
        data_ = nullptr;
        throw std::bad_alloc();
    }
#endif
}
Buffer::~Buffer() {
    if (!data_)
        return;
    if (committed_ <= Spare::largest) {
        auto &kept = spare();
        const std::scoped_lock lock(kept.mutex);
        if (kept.count < kept.mappings.size()) {
            kept.mappings[kept.count++] = {data_, capacity_, committed_};
            return;
        }
    }
#if defined(_WIN32)
    VirtualFree(data_, 0, MEM_RELEASE);
#else
    munmap(data_, capacity_);
#endif
}
void Buffer::commit(std::size_t size) {
    if (size > capacity_)
        throw std::bad_alloc();
    if (size <= committed_)
        return;
#if defined(_WIN32)
    if (!VirtualAlloc(data_, size, MEM_COMMIT, PAGE_READWRITE))
        throw std::bad_alloc();
#endif
    committed_ = size;
}
} // namespace ocg::memory
