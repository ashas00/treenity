// A hash map written by hand for the client index (subject VI.5, VI.9, ADR 0008): the subject
// forbids the standard hash maps for it and asks for explicit collision resolution.
export module hash_map;

import std;

// FNV-1a, 64 bits: for each byte, XOR it into the hash, then multiply by the FNV prime.
// Short, and spreads names that differ in one character over different buckets.
export struct Fnv1a {
    [[nodiscard]] std::uint64_t operator()(std::string_view key) const {
        std::uint64_t hash = 14'695'981'039'346'656'037ULL;
        for (const char c : key) {
            hash ^= static_cast<unsigned char>(c);
            hash *= 1'099'511'628'211ULL;
        }
        return hash;
    }
};

// String keys, separate chaining: a key goes to bucket hash(key) % bucket_count, and a bucket
// holds every entry that lands there. Hash is a parameter so the tests can send every key to
// one bucket.
// Not thread-safe: which threads use the client index is for ADR 0006.
export template <typename Value, typename Hash = Fnv1a>
class HashMap {
public:
    // Returns true if the key was new, false if its value was replaced.
    bool insert_or_assign(std::string key, Value value) {
        if (Value* existing = find(key)) {
            *existing = std::move(value);
            return false;
        }
        // Grow before the load factor passes 3/4, so chains stay short on average.
        if ((size_ + 1) * 4 > buckets_.size() * 3) {
            rehash(buckets_.size() * 2);
        }
        buckets_[bucket_index(key)].push_back(Entry{std::move(key), std::move(value)});
        ++size_;
        return true;
    }

    // nullptr if the key is absent. The pointer is valid until the next insert or erase:
    // both may move entries (rehash, swap with the last entry of the bucket).
    [[nodiscard]] Value* find(std::string_view key) {
        for (Entry& entry : buckets_[bucket_index(key)]) {
            if (entry.key == key) {
                return &entry.value;
            }
        }
        return nullptr;
    }

    [[nodiscard]] const Value* find(std::string_view key) const {
        for (const Entry& entry : buckets_[bucket_index(key)]) {
            if (entry.key == key) {
                return &entry.value;
            }
        }
        return nullptr;
    }

    // Returns whether the key was there.
    bool erase(std::string_view key) {
        Bucket& bucket = buckets_[bucket_index(key)];
        const auto found = std::ranges::find(bucket, key, &Entry::key);
        if (found == bucket.end()) {
            return false;
        }
        // Order inside a bucket does not matter, so the last entry takes the erased one's place
        // and nothing after it has to shift.
        std::swap(*found, bucket.back());
        bucket.pop_back();
        --size_;
        return true;
    }

    [[nodiscard]] std::size_t size() const { return size_; }

    // For the tests: lets them check that the table grows.
    [[nodiscard]] std::size_t bucket_count() const { return buckets_.size(); }

private:
    struct Entry {
        std::string key;
        Value value;
    };
    // A vector, not a linked list: chains hold less than one entry on average, and a vector
    // keeps them in one block of memory.
    using Bucket = std::vector<Entry>;

    static constexpr std::size_t kInitialBucketCount = 8;

    [[nodiscard]] std::size_t bucket_index(std::string_view key) const {
        return hash_(key) % buckets_.size();
    }

    // Every entry moves to the bucket its hash picks in the bigger table.
    void rehash(std::size_t bucket_count) {
        std::vector<Bucket> old = std::exchange(buckets_, std::vector<Bucket>(bucket_count));
        for (Bucket& bucket : old) {
            for (Entry& entry : bucket) {
                buckets_[bucket_index(entry.key)].push_back(std::move(entry));
            }
        }
    }

    std::vector<Bucket> buckets_ = std::vector<Bucket>(kInitialBucketCount);
    std::size_t size_ = 0;
    Hash hash_;
};
