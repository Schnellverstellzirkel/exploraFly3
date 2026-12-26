#pragma once
#include "trial.hpp"
#include <algorithm>

namespace fly::itinerary::verify {
constexpr int rate = Timeline::hz;
constexpr int leg = 15 * rate;
constexpr int duration = 4 * leg;
constexpr int extra = 15 * rate;
constexpr int batch = 16;
static_assert(duration % batch == 0 && extra % batch == 0);

constexpr std::array epochs{0., 5.75, 23., 91.4, 352.8, 1800., 12998.};

constexpr int phases = 64;
constexpr double phaseSeconds = 21600. / phases;

inline void require(bool condition, const char *message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// For every group of ticks include all grid cells the XY footprint can
// touch. Bilinear heights over a cell never exceed the largest corner.
struct Sweep {
    double x0 = 1.e30, x1 = -1.e30, y0 = 1.e30, y1 = -1.e30, z0 = 1.e30;

    void add(Point p) {
        require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z),
                "Non-finite simulated position");
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
        z0 = std::min(z0, p.z);
    }

    double clearance(const Terrain &f, double margin) const {
        double left = (x0 - margin - f.origin.x) / gridStep;
        double right = (x1 + margin - f.origin.x) / gridStep;
        double bottom = (y0 - margin - f.origin.y) / gridStep;
        double top = (y1 + margin - f.origin.y) / gridStep;
        require(left >= 0 && bottom >= 0 && right < f.width - 1 && top < f.height - 1,
                "Left survey tile");
        uint16_t peak{};
        for (int j = int(bottom); j <= int(top) + 1; ++j) {
            for (int i = int(left); i <= int(right) + 1; ++i) {
                peak = std::max(peak, f.values[j * f.width + i]);
            }
        }
        return z0 - std::max(0., altitude(peak));
    }
};
} // namespace fly::itinerary::verify
