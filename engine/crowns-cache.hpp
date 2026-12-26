#pragma once
#include "crowns-stream.hpp"
#include <cassert>

namespace fly::crown_stream {
// Each chunk holds four 32-tree draw groups. CPU metadata maps pages
// to one or more immutable spans in a 56 MiB device-local pool.
inline constexpr unsigned perIsland = 320 * 320;
inline constexpr unsigned chunk = 128;
inline constexpr unsigned capacity = 56 * 1024 * 1024 / sizeof(PackedCrown);
inline constexpr unsigned chunks = capacity / chunk;
inline constexpr uint16_t none = UINT16_MAX;
static_assert(chunks < none && chunks % 64 == 0 && crownCapacity < none);

struct Run {
    uint32_t first;  // First record in the resident GPU buffer.
    uint32_t source; // Offset from the start of this generated page.
    uint32_t count;
};

class OrderedSlots {
    std::array<uint64_t, chunks / 64> occupied{};
    unsigned cursor{};

  public:
    // The cache checks capacity before calling this. Prefer adjacent
    // addresses to coalesce copies and draws within the page.
    uint16_t take() {
        unsigned word = cursor / 64;
        uint64_t bits = ~occupied[word] & (~uint64_t(0) << (cursor % 64));
        while (!bits) {
            word = (word + 1) % occupied.size();
            bits = ~occupied[word];
        }
        unsigned bit = std::countr_zero(bits);
        occupied[word] |= uint64_t(1) << bit;
        unsigned index = word * 64 + bit;
        cursor = (index + 1) % chunks;
        return uint16_t(index);
    }

    void drop(unsigned index) {
        auto &word = occupied[index / 64];
        auto bit = uint64_t(1) << (index % 64);
        assert(word & bit);
        word &= ~bit;
    }
};

// The rendering thread owns this table. It can discard a page immediately
// but only reuses its space after the fence covering its last draw signals.
template <unsigned frames = 2, class Slots = OrderedSlots> class Cache {
    static_assert(frames > 0);

    struct Page {
        uint16_t first = none, count = none;
    };

    struct Chain {
        uint16_t first = none, last = none;
    };

    std::array<Chain, frames> retired;
    std::vector<Page> table = std::vector<Page>(2 * perIsland);
    std::vector<uint16_t> next = std::vector<uint16_t>(chunks);
    Slots slots;
    unsigned used{};

    static constexpr unsigned id(Request key) {
        assert(key.page < perIsland && unsigned(key.region) < 2);
        return unsigned(key.region) * perIsland + key.page;
    }

  public:
    // A cached empty page is valid. Its source may represent open water.
    bool contains(Request key) const { return table[id(key)].count != none; }

    unsigned liveChunks() const { return used; }

    unsigned available() const { return (chunks - used) * chunk; }

    bool insert(Request key, unsigned count) {
        auto &p = table[id(key)];
        if (p.count != none || count > crownCapacity || count > available()) {
            return false;
        }
        p.count = uint16_t(count);
        auto link = &p.first;
        for (unsigned i = 0; i < count; i += chunk) {
            auto slot = slots.take();
            *link = slot;
            link = &next[slot];
            ++used;
        }
        *link = none;
        return true;
    }

    // Visit spans in the same order as the page generator. All spans
    // except the final one are multiples of the chunk size.
    template <class Callback> void visit(Request key, Callback callback) const {
        auto p = table[id(key)];
        if (p.first == none) {
            return;
        }
        unsigned base = 0;
        for (unsigned first = p.first; first != none;) {
            auto last = first;
            while (next[last] == last + 1) {
                ++last;
            }
            auto n = std::min(chunk * (last + 1 - first), p.count - base);
            callback(Run{chunk * first, base, n});
            base += n;
            first = next[last];
        }
    }

    bool retire(unsigned frame, Request key) {
        assert(frame < frames);
        auto &p = table[id(key)];
        if (p.count == none) {
            return false;
        }
        if (p.first != none) {
            auto &list = retired[frame];
            if (list.last == none) {
                list.first = p.first;
            } else {
                next[list.last] = p.first;
            }
            list.last = p.first;
            while (next[list.last] != none) {
                list.last = next[list.last];
            }
        }
        p = {};
        return true;
    }

    // Call only after Frame::wait() on the same retirement slot.
    void reclaim(unsigned frame) {
        assert(frame < frames);
        auto &list = retired[frame];
        for (auto slot = list.first; slot != none; slot = next[slot]) {
            slots.drop(slot);
            --used;
        }
        list = {};
    }
};
} // namespace fly::crown_stream
