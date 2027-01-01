#pragma once
#include "villages_data.hpp"
#include "regions.hpp"
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace fly::village {
// Dimensions in metres, centre relative to island centre, angle CCW from east.
// Flags reserve a roof (0), entrance (1), separate structure (2),
// a service building with a vehicle door along its positive axis (3),
// or a drive with semicircular end caps (4). A drive length measures
// its centreline. Its width is the complete disturbed strip.
struct Enclosure {
    double x, y, angle, length, width;
    int flag = 2, region = 1;
};

// Bounds of a stand of grass with one management history. Radii are
// half-extents in the along- and across-row directions, in metres.
struct Meadow {
    double x, y, angle, a, b;
    uint32_t harvest; // linear diffuse response and state of the sward
    int region;
};

void enclose(std::vector<Enclosure> &boxes, const Roof &roof, int region);
std::vector<uint32_t> makeClearance(std::span<const Enclosure> boxes,
                                    std::span<const Meadow> fields = {});

// The crown streamer uses the same 128 m page grid. Resolve the sparse
// directory once per page, outside its inner loop.
struct CoverPage {
    std::span<const uint32_t> table;
    uint32_t offset{};

    explicit operator bool() const { return offset != 0; }

    // x, y are local to the page. Signed metres capped at 8 outside.
    // The streamer can reserve the outer crown at a roof or landing
    // while still permitting roadside branches to overhang a drive.
    double clearance(double x, double y, double roofMargin = 0.) const {
        if (!offset) {
            return 8.;
        }
        int i = int(x) / 32, j = int(y) / 32;
        auto list = table[offset + j * 4 + i];
        double result = 8.;
        x -= 32 * (i + .5);
        y -= 32 * (j + .5);
        for (unsigned k = 0, n = list & 255, at = list >> 8; k < n; k++, at += 3) {
            uint32_t centre = table[at], axis = table[at + 1], extent = table[at + 2];
            double dx = x - int16_t(centre) / 256., dy = y - int16_t(centre >> 16) / 256.;
            double c = int16_t(axis) / 32767., s = int16_t(axis >> 16) / 32767.;
            double a = std::abs(dx * c + dy * s) - (extent & 16383) / 256.;
            double v = std::abs(dy * c - dx * s), width = ((extent >> 16) & 16383) / 256.;
            if (extent & 0x8000u) {
                result = std::min(result, std::hypot(std::max(a, 0.), v) - width);
                continue;
            }
            double b = v - width;
            double d = a > 0 && b > 0 ? std::sqrt(a * a + b * b) : std::max(a, b);
            result = std::min(result, (extent >> 30) == 2 ? d : d - roofMargin);
        }
        return result;
    }
};

inline CoverPage pageAt(std::span<const uint32_t> table, int region, int i, int j) {
    if (unsigned(region) >= filenames.size() || table.size() < 3 * filenames.size()) {
        return {};
    }
    auto header = table.subspan(region * 3);
    int u = i - int(header[0] & 65535);
    int v = j - int(header[0] >> 16);
    unsigned width = header[1] & 65535;
    if (unsigned(u) >= width || unsigned(v) >= (header[1] >> 16)) {
        return {};
    }
    return {table, table[header[2] + v * width + u] & 0x7fffffffu};
}

// Island metres from the southwest sample, as in villageClearance in GLSL.
inline double clearance(std::span<const uint32_t> table, int region, double x, double y) {
    if (!(x >= 0. && y >= 0. && x < 40960. && y < 40960.)) {
        return 8.;
    }
    int i = int(x) / 128, j = int(y) / 128;
    return pageAt(table, region, i, j).clearance(x - i * 128, y - j * 128);
}
} // namespace fly::village
