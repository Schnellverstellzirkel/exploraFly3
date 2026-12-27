#include "villages_clearance.hpp"
#include "regions.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace fly::village {
namespace {
constexpr int regions = int(filenames.size());
constexpr int tile = 32, perPage = 4;
constexpr int side = 40960 / tile;
constexpr double saturation = 8.;

uint32_t pair(int x, int y) {
    return uint16_t(x) | (uint32_t(uint16_t(y)) << 16);
}

struct Item {
    uint32_t key, centre, axis, extent;
};

struct Range {
    int west = side, south = side, east = -1, north = -1;

    int width() const { return east - west + 1; }

    int height() const { return north - south + 1; }
};
} // namespace

void enclose(std::vector<Enclosure> &boxes, const Roof &roof, int region) {
    double x = roof.east / 64., y = roof.north / 64., a = roof.turn * std::numbers::pi / 32768.;
    bool service = roof.use == Use::barn || roof.use == Use::store;
    boxes.push_back({x, y, a, roof.length * .25, roof.width * .25, service ? 3 : 0, region});
    if ((roof.use == Use::home || roof.use == Use::cabin) && roof.length >= 22 && roof.eave >= 32) {
        double advance = roof.width * .125 + 1.225;
        boxes.push_back(
            {x + std::sin(a) * advance, y - std::cos(a) * advance, a, 2.86, 2.45, 1, region});
    }
}

// Build a small sparse directory at load time. Each active tile gets a
// contiguous copy of just the boxes within reach. No index reads per box.
std::vector<uint32_t> makeClearance(std::span<const Enclosure> boxes) {
    std::array<Range, regions> bounds{};
    std::vector<Item> items;
    items.reserve(boxes.size() * 4);
    for (auto &q : boxes) {
        if (!(q.region >= 0 && q.region < regions && q.flag >= 0 && q.flag <= 4 && q.length > 0. &&
              q.length <= 120 && q.width > 0. && q.width <= (q.flag == 4 ? 12 : 120) &&
              std::abs(q.x) <= 20480 && std::abs(q.y) <= 20480 && std::isfinite(q.angle))) {
            throw std::runtime_error("Invalid settlement enclosure");
        }
        double x = q.x + 20480, y = q.y + 20480;
        double c = std::cos(q.angle), s = std::sin(q.angle);
        double rx = .5 * (std::abs(c) * q.length + (q.flag == 4 ? 1. : std::abs(s)) * q.width) +
                    saturation + .01;
        double ry = .5 * (std::abs(s) * q.length + (q.flag == 4 ? 1. : std::abs(c)) * q.width) +
                    saturation + .01;
        auto coord = [](double p) { return std::clamp(int(p / tile), 0, side - 1); };
        auto axis = pair(int(std::lround(32767 * c)), int(std::lround(32767 * s)));
        // Two fourteen-bit dimensions leave room for shape and surface type.
        auto extent = pair(int(std::lround(q.length * 128)), int(std::lround(q.width * 128))) |
                      ((uint32_t(q.flag) & 3u) << 30) | ((uint32_t(q.flag) & 4u) << 13);
        auto &r = bounds[q.region];
        for (int j = coord(y - ry); j <= coord(y + ry); j++) {
            for (int i = coord(x - rx); i <= coord(x + rx); i++) {
                int px = i / perPage, py = j / perPage;
                r.west = std::min(r.west, px);
                r.south = std::min(r.south, py);
                r.east = std::max(r.east, px);
                r.north = std::max(r.north, py);
                uint32_t key = (q.region << 22) | (py << 13) | (px << 4) |
                               ((j % perPage) * perPage + (i % perPage));
                auto centre = pair(int(std::lround((x - tile * (i + .5)) * 256)),
                                   int(std::lround((y - tile * (j + .5)) * 256)));
                items.push_back({key, centre, axis, extent});
            }
        }
    }
    std::sort(items.begin(), items.end(), [](auto a, auto b) { return a.key < b.key; });
    std::vector<uint32_t> out(3 * regions, 0);
    out.reserve(3 * regions + 6 * items.size());
    for (int i = 0; i < regions; i++) {
        auto r = bounds[i];
        if (r.east < 0) {
            continue;
        }
        out[3 * i] = pair(r.west, r.south);
        out[3 * i + 1] = pair(r.width(), r.height());
        out[3 * i + 2] = uint32_t(out.size());
        out.resize(out.size() + r.width() * r.height());
    }
    for (auto q : items) {
        int i = q.key >> 22;
        auto r = bounds[i];
        int u = int((q.key >> 4) & 511) - r.west;
        int v = int((q.key >> 13) & 511) - r.south;
        size_t at = out[3 * i + 2] + u + v * r.width();
        if (!out[at]) {
            out[at] = uint32_t(out.size());
            out.resize(out.size() + 16);
        }
        auto &head = out[out[at] + (q.key & 15)];
        if ((head & 255) == 255 || out.size() >= (1u << 24)) {
            throw std::runtime_error("Settlement tile over capacity");
        }
        if (!head) {
            head = uint32_t(out.size()) << 8;
        }
        ++head;
        out.insert(out.end(), {q.centre, q.axis, q.extent});
    }
    return out;
}

double clearance(std::span<const uint32_t> table, int region, double x, double y) {
    if (region < 0 || region >= regions || table.size() < 3 * regions ||
        !(x >= 0 && y >= 0 && x < 40960 && y < 40960)) {
        return saturation;
    }
    int i = int(x) / tile, j = int(y) / tile;
    auto header = table.subspan(region * 3);
    int u = i / perPage - int(header[0] & 65535);
    int v = j / perPage - int(header[0] >> 16);
    unsigned width = header[1] & 65535;
    if (unsigned(u) >= width || unsigned(v) >= (header[1] >> 16)) {
        return saturation;
    }
    auto page = table[header[2] + v * width + u];
    if (!page) {
        return saturation;
    }
    auto list = table[page + (j % perPage) * perPage + (i % perPage)];
    double result = saturation;
    x -= tile * (i + .5);
    y -= tile * (j + .5);
    for (unsigned k = 0, n = list & 255, at = list >> 8; k < n; k++, at += 3) {
        uint32_t centre = table[at], axis = table[at + 1], extent = table[at + 2];
        double dx = x - int16_t(centre) / 256., dy = y - int16_t(centre >> 16) / 256.;
        double c = int16_t(axis) / 32767., s = int16_t(axis >> 16) / 32767.;
        double a = std::abs(dx * c + dy * s) - (extent & 16383) / 256.;
        if (extent & 0x8000u) {
            double distance = std::hypot(std::max(a, 0.), dy * c - dx * s);
            result = std::min(result, distance - ((extent >> 16) & 16383) / 256.);
            continue;
        }
        double b = std::abs(dy * c - dx * s) - ((extent >> 16) & 16383) / 256.;
        result = std::min(result, a > 0 && b > 0 ? std::sqrt(a * a + b * b) : std::max(a, b));
    }
    return result;
}
} // namespace fly::village
