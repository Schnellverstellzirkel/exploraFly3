#pragma once
#include "contact.hpp"
#include "contact.lakes.hpp"
#include "contact.surface.hpp"
#include "erosion.hpp"
#include <optional>

namespace fly::contact {
inline erosion::detail::Cell read(const Terrain &field, int x, int y, ContactSurface surface) {
    auto cell = erosion::detail::read(field, x, y, 0., {});
    if (surface.lakes) {
        cell.protectedMask |= surface.lakes->guard(x, y);
    }
    return cell;
}

// Single-step cache shared by the shell components. Only needed after
// broad rejection. The bounded erosion stays inside the same four source
// extrema, so the survey bound can be used without expanding it.
struct VertexCache {
    const Terrain &field;
    ContactSurface surface;
    mutable std::optional<erosion::detail::Cell> source;
    mutable uint32_t tags[64]{};
    mutable double values[64];

    VertexCache(const Terrain &t, ContactSurface s) : field(t), surface(s) {}

    double operator()(int i, int j, double linear) const {
        if (!surface.detailed || (i % cuts == 0 && j % cuts == 0)) {
            return linear;
        }
        static_assert(4 * gridSide * cuts <= 65536);
        uint32_t tag = (uint32_t(j) << 16) | unsigned(i);
        int slot = (j & 7) * 8 + (i & 7);
        if (tags[slot] == tag) {
            return values[slot];
        }
        int x = std::min(i / cuts, field.width - 2), y = std::min(j / cuts, field.height - 2);
        if (!source || x != source->i || y != source->j) {
            source = read(field, x, y, surface);
        }
        double z = source->sample(double(i - x * cuts) / cuts, double(j - y * cuts) / cuts);
        tags[slot] = tag;
        values[slot] = z;
        return z;
    }
};
} // namespace fly::contact
