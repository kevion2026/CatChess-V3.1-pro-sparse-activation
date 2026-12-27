#pragma once

// The version protects four entries while their atomic fields are updated.
// Readers use a consistent snapshot or continue the search without a cache hit.
class V5SharedTable {
    struct Slot {
        std::atomic<uint64_t> key{0};
        std::atomic<uint64_t> data{0};
    };
    static constexpr unsigned BucketSize = 4;
    static constexpr unsigned Buckets = TT_SIZE / BucketSize;
    struct alignas(64) Bucket { Slot slots[BucketSize]; };
    static_assert(sizeof(Bucket) == 64 && std::atomic<uint64_t>::is_always_lock_free);
    Bucket buckets[Buckets];
    std::atomic<uint32_t> versions[Buckets]{};

    static unsigned index(uint64_t key) {
        return unsigned(key * 0x9e3779b97f4a7c15ULL >> (64 - TT_BITS)) / BucketSize;
    }

    static uint64_t encode(const TTEntry& entry) {
        uint64_t data;
        std::memcpy(&data, &entry.score, sizeof data);
        return data;
    }

    static TTEntry decode(uint64_t key, uint64_t data) {
        TTEntry entry{};
        entry.key = key;
        std::memcpy(&entry.score, &data, sizeof data);
        return entry;
    }

public:
    void clear() {
        // Called only by the coordinator between commands, while all workers are idle.
        for (auto& bucket : buckets) {
            for (auto& slot : bucket.slots) {
                slot.key.store(0, std::memory_order_relaxed);
                slot.data.store(0, std::memory_order_relaxed);
            }
        }
    }

    bool probe(uint64_t key, TTEntry& result) const {
        if (!key) return false;
        const unsigned bucket = index(key);
        const auto& version = versions[bucket];
        const uint32_t before = version.load(std::memory_order_acquire);
        if (before & 1) return false;
        for (const auto& slot : buckets[bucket].slots) {
            if (slot.key.load(std::memory_order_relaxed) != key) continue;
            const uint64_t data = slot.data.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (version.load(std::memory_order_relaxed) != before) return false;
            result = decode(key, data);
            return true;
        }
        return false;
    }

    void store(TTEntry entry) {
        if (!entry.key) return;
        const unsigned bucket = index(entry.key);
        auto& version = versions[bucket];
        uint32_t before = version.load(std::memory_order_relaxed);
        if ((before & 1) || !version.compare_exchange_strong(
                before, before + 1, std::memory_order_acq_rel, std::memory_order_relaxed)) return;
        std::atomic_thread_fence(std::memory_order_release);

        const unsigned generation = entry.flag & 252;
        Slot* replacement = nullptr;
        int lowestQuality = 100000;
        for (auto& slot : buckets[bucket].slots) {
            const uint64_t key = slot.key.load(std::memory_order_relaxed);
            if (!key) {
                if (lowestQuality != -10000) replacement = &slot;
                lowestQuality = -10000;
                continue;
            }
            const TTEntry existing = decode(key, slot.data.load(std::memory_order_relaxed));
            if (key == entry.key) {
                if (entry.depth + 3 < existing.depth && (entry.flag & 3) != 0) {
                    entry = existing;
                    entry.flag = uint8_t((existing.flag & 3) | generation);
                } else if (!entry.mv) {
                    entry.mv = existing.mv;
                }
                replacement = &slot;
                break;
            }
            const int age = uint8_t(generation - (existing.flag & 252)) / 4;
            const int quality = existing.depth - 8 * age;
            if (quality < lowestQuality) {
                lowestQuality = quality;
                replacement = &slot;
            }
        }
        replacement->data.store(encode(entry), std::memory_order_relaxed);
        replacement->key.store(entry.key, std::memory_order_relaxed);
        version.store(before + 2, std::memory_order_release);
    }
};

static V5SharedTable sharedTable;
