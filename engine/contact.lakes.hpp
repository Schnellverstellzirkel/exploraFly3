#pragma once
#include "resident_runs.hpp"
#include <cassert>
#include <memory>

namespace fly {
namespace joint {
struct Exposure;
} // namespace joint
namespace shore {
struct Chart;
} // namespace shore
// The shader needs one bit per corner, telling whether any lake tap
// contributed to its 5x5 filter. Retain the source spans by row and
// query that support on demand instead of retaining a full R8 atlas.
struct ContactLakes {
    struct Span {
        uint16_t left, right;
    };

    std::vector<uint32_t> row;
    std::vector<Span> spans;
    // The flight sweep and renderer see the same immutable shore geometry.
    std::shared_ptr<const shore::Chart> shoreline;
    std::shared_ptr<const joint::Exposure> cliffs;

    void assign(const Terrain &field, std::span<const resident::Run> runs) {
        shoreline.reset();
        cliffs.reset();
        row.clear();
        spans.clear();
        if (runs.empty()) {
            return;
        }
        assert(field.width <= UINT16_MAX);
        row.resize(field.height + 1);
        spans.resize(runs.size());
        for (auto r : runs) {
            ++row[r.y];
        }
        for (int i = 1; i <= field.height; ++i) {
            row[i] += row[i - 1];
        }
        for (auto r : runs) {
            spans[--row[r.y]] = {uint16_t(r.left), uint16_t(r.right)};
        }
        for (int i = 0; i < field.height; ++i) {
            auto a = spans.begin() + row[i], b = spans.begin() + row[i + 1];
            std::sort(a, b, [](Span l, Span r) { return l.left < r.left; });
        }
    }

    // Bits in SW, SE, NW, NE order. A positive contribution is
    // equivalent to intersection with a radius-two rectangular tap.
    unsigned guard(int x, int y) const {
        unsigned mask = 0;
        int last = std::min(y + 3, int(row.size()) - 2);
        for (int j = std::max(0, y - 2); j <= last; ++j) {
            auto a = spans.begin() + row[j], b = spans.begin() + row[j + 1];
            a = std::lower_bound(a, b, x - 1, [](Span r, int left) { return r.right < left; });
            unsigned side = 0;
            for (; a != b && a->left <= x + 3; ++a) {
                side |= unsigned(a->left <= x + 2) | (unsigned(a->right > x - 1) << 1);
            }
            if (j <= y + 2) {
                mask |= side;
            }
            if (j >= y - 1) {
                mask |= side << 2;
            }
        }
        return mask;
    }
};
} // namespace fly
