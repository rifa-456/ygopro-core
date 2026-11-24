// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <vector>
namespace ocg::lua_clone {
class Region;
/** A run of a heap's bytes that differ from the full copy a snapshot is kept against. */
struct HeapDifference {
    std::uint32_t offset;
    std::uint32_t size;
};
/**
 * A heap at one moment, kept as its differences from a full copy of the same heap taken before (delta encoding against
 * a key frame). Two snapshots a few steps apart differ in well under one byte in a hundred, so a snapshot holds little
 * of its own. A full copy holds none: the copy is the snapshot.
 */
struct HeapSnapshot {
    /** The full copy the snapshot is kept against, shared with the other snapshots kept against it. */
    std::shared_ptr<const std::vector<unsigned char>> full;
    /** The runs that differ from the full copy, in order of offset; any byte past the copy's end is in one. */
    std::vector<HeapDifference> differences;
    /** The bytes of the runs, one run after another. */
    std::vector<unsigned char> bytes;
    /** How many bytes the heap spanned. */
    std::size_t extent{};
    std::size_t allocations{};
    std::size_t releases{};
    /** Returns the bytes the snapshot holds of its own, the full copy it shares not counted. */
    std::size_t held() const noexcept {
        return bytes.size() + (differences.size() * sizeof(HeapDifference));
    }
};
class Heap {
  public:
    explicit Heap(std::size_t capacity = 256u * 1024u * 1024u);
    ~Heap();
    Heap(const Heap &) = delete;
    Heap &operator=(const Heap &) = delete;
    std::size_t allocations{};
    std::size_t releases{};
    std::size_t fail_after = std::numeric_limits<std::size_t>::max();
    static void *allocate(void *opaque, void *previous, std::size_t old_size,
                          std::size_t size) noexcept;
    void release_all() noexcept;
    void copy(const Heap &source);
    std::pair<std::uintptr_t, std::size_t> extent() const noexcept;
    bool empty() const noexcept;
    std::vector<std::pair<std::uintptr_t, std::size_t>> blocks() const;
    /**
     * Returns the heap as it stands. The snapshot is kept against the heap's last full copy until what the snapshots
     * kept against it hold in all has reached the copy's own size; then the heap is copied in full again, and that
     * copy is the one later snapshots are kept against. Renting until the rent has paid for a purchase holds at most
     * twice what the best choice of full copies would (ski rental, Karlin et al. 1988).
     */
    HeapSnapshot snapshot();
    void restore(const HeapSnapshot &snapshot);
    std::uint64_t fingerprint() const;

  private:
    std::size_t capacity_;
    std::unique_ptr<Region> region_;
    /** The last full copy, which snapshots are kept against. */
    std::shared_ptr<const std::vector<unsigned char>> full_;
    /** What the snapshots kept against the last full copy hold in all. */
    std::size_t rented_{};
};
} // namespace ocg::lua_clone
