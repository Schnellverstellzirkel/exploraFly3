#include "villages.hpp"
#include "driveway.hpp"
#include "field_edges.hpp"
#include "survey.hpp"
#include "villages_footing.hpp"
#include "villages_clearance.hpp"
#include "plots_enclosures.hpp"
#include "crowns.hpp"
#include "crowns-format.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <zstd.h>

namespace fly {
namespace {
using village::Roof;
using village::Structure;
using village::Surface;
using village::Use;

constexpr uint8_t styleNorway = 0;
constexpr uint8_t styleSkye = 1;
constexpr uint8_t styleIceland = 2;
constexpr uint32_t propFinishTag = 254u;

struct alignas(16) Instance {
    F4 origin; // camera-relative base and packed footing (or fence slope for props)
    uint32_t axis, dimension, finish, bounds;
};

static_assert(sizeof(Instance) == 32);

uint32_t snorm(double x) {
    return uint16_t(std::lround(32767 * std::clamp(x, -1., 1.)));
}

uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

uint32_t hash2(int32_t x, int32_t y, uint32_t seed = 0) {
    return hash32(uint32_t(x) * 374761393u ^ uint32_t(y) * 668265263u ^ (seed * 2246822519u));
}

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9e3779b9u) {}
    uint32_t next() {
        s = s * 1664525u + 1013904223u;
        return hash32(s);
    }
    double uniform() { return double(next() >> 8) * (1. / 16777216.); }
    double range(double lo, double hi) { return lo + (hi - lo) * uniform(); }
    int randint(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }
};

uint8_t styleFor(Region id) {
    if (id == Region::skye) {
        return styleSkye;
    }
    if (id == Region::tundra) {
        return styleIceland;
    }
    return styleNorway;
}

Villages::Building placeRoof(const Terrain &field, Point centre, Roof r, const ContactLakes *lakes,
                             std::vector<village::TreadCurve> &stairs, uint8_t style = styleNorway) {
    Point p = centre + V3{r.east / 64., r.north / 64., 0};
    double angle = r.turn * (pi / 32768);
    uint32_t axis = snorm(std::cos(angle)) | (snorm(std::sin(angle)) << 16);
    V3 u{int16_t(axis) / 32767., int16_t(axis >> 16) / 32767., 0}, v = cross(zenith, u);
    double a = r.length * .125, b = r.width * .125, eave = r.eave / 16., rise = r.rise / 16.;
    auto foundation = village::footing(field, lakes, p, u, v, a, b, eave, r.use);
    p.z = foundation.anchor;
    auto support = foundation.pack();
    double skirt = village::Footing::unpack(support).skirt;
    // Maximal envelope includes the eaves, chimney cap and subgrade support.
    double height = std::max(skirt, eave + rise + 1.6);
    float radius = float(std::sqrt(a * a + b * b + height * height) + 2.);
    uint32_t shape = uint32_t(r.length) | (uint32_t(r.width) << 8) | (uint32_t(r.eave) << 16) |
                     (uint32_t(r.rise) << 24);
    uint32_t finish =
        uint32_t(r.use) | (uint32_t(style & 7u) << 4) | (uint32_t(r.variant) << 8);
    // Compact upper bounds on terrain residual in concentric shells. Sample
    // both possible triangulations on 2.5, 5 and 10 m sub-grids. These
    // are also bounds for the bilinear interpolation. An arbitrary
    // point in a sub-cell is within one sub-cell diagonal of all corners.
    auto enc = [](double t) { return int8_t(std::lround(127 * std::clamp(t, -1., 1.))); };
    V3 gradient = field.gradient(p.x, p.y, 15.);
    int8_t gx = enc(gradient.x), gy = enc(gradient.y);
    finish |= (uint32_t(uint8_t(gx)) << 16) | (uint32_t(uint8_t(gy)) << 24);
    constexpr std::array divisions{4, 4, 4, 2, 2, 1};
    constexpr double radii[]{10, 16, 24, 36, 52, 74};
    std::array<double, std::size(radii)> limit{}, error{};
    for (int k = 0; k < int(limit.size()); k++) {
        double extent = radii[k] + gridStep * 1.415 / divisions[k] + .07;
        limit[k] = extent * extent;
    }
    int ix = int((p.x - field.origin.x) / gridStep);
    int iy = int((p.y - field.origin.y) / gridStep);
    int step = int(std::ceil((std::hypot(a, b) + 80) / gridStep)) + 1;
    for (int y = std::max(0, iy - step); y < std::min(field.height - 1, iy + step + 2); ++y) {
        for (int x = std::max(0, ix - step); x < std::min(field.width - 1, ix + step + 2); ++x) {
            double x0 = field.origin.x - p.x + x * gridStep,
                   y0 = field.origin.y - p.y + y * gridStep;
            double east = std::abs(x0 * u.x + y0 * u.y) - a;
            double north = std::abs(x0 * v.x + y0 * v.y) - b;
            double delta = std::max(east, north);
            if (delta > radii[5] + gridStep * 1.415 + .1) {
                continue;
            }
            int samples = delta <= radii[2] + gridStep * 1.415 + .1   ? 4
                          : delta <= radii[4] + gridStep * 1.415 + .1 ? 2
                                                                      : 1;
            double sub = gridStep / samples;
            auto cell = field.values.data() + y * field.width + x;
            double z = altitude(cell[0]) - p.z;
            double zx = altitude(cell[1]) - p.z - z;
            double zy = altitude(cell[field.width]) - p.z - z;
            double zxy = altitude(cell[field.width + 1]) - p.z - z - zx - zy;
            for (int j = 0; j < samples; ++j) {
                for (int i = 0; i < samples; ++i) {
                    double dx = x0 + i * sub, dy = y0 + j * sub;
                    double du = std::max(0., std::abs(dx * u.x + dy * u.y) - a);
                    double dv = std::max(0., std::abs(dx * v.x + dy * v.y) - b);
                    double dist = du * du + dv * dv;
                    if (dist > limit.back()) {
                        continue;
                    }
                    double base = z + (zx * i + zy * j) / samples - (dx * gx + dy * gy) / 127.;
                    double e1 = base + zxy * (std::min(i, j) / double(samples));
                    double e2 = base + zxy * (std::max(0, i + j - samples) / double(samples));
                    double e = std::max(std::abs(e1), std::abs(e2));
                    int k = 0;
                    while (dist > limit[k]) {
                        ++k;
                    }
                    error[k] = std::max(e, error[k]);
                }
            }
        }
    }
    uint32_t bounds = 0;
    double padding = 0;
    for (int k = 0; k < int(error.size()); k++) {
        padding = std::max(padding, error[k]);
        auto encoded = uint32_t(std::min(31., std::ceil(3.5 * std::sqrt(padding))));
        bounds |= encoded << (5 * k);
    }
    auto extent = uint32_t(std::ceil(radius * 16));
    if (foundation.descent[0] > 0) {
        stairs.push_back(foundation.levels());
        extent |= uint32_t(stairs.size()) << 11;
    }
    return {p, extent, support, axis, shape, finish, bounds};
}

// Self-contained EFL1 road table reader so standalone targets (such as tests/villages)
// can read road topology without requiring engine/lanes.o to be linked.
struct LaneData {
    static constexpr uint32_t rootSide = 320;
    static constexpr uint32_t roots = 2 * rootSide * rootSide;
    static constexpr uint32_t magic = 0x314c4645;
    static constexpr uint32_t maxBytes = 32 * 1024 * 1024;
    std::vector<uint32_t> words;

    bool load(const char *path = "assets/lanes.efl") {
        words.clear();
        auto close = [](FILE *f) { std::fclose(f); };
        std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
        if (!f || std::fseek(f.get(), 0, SEEK_END)) {
            return false;
        }
        long size = std::ftell(f.get());
        std::rewind(f.get());
        uint32_t header[2]{};
        if (size <= 8 || size_t(size) > ZSTD_compressBound(maxBytes) + 8 ||
            std::fread(header, 1, 8, f.get()) != 8 || header[0] != magic ||
            header[1] > maxBytes / 4 || header[1] < roots || (header[1] & 1u)) {
            return false;
        }
        std::vector<uint32_t> decoded(header[1]);
        std::vector<uint8_t> in(size_t(size) - 8);
        if (std::fread(in.data(), 1, in.size(), f.get()) != in.size() ||
            ZSTD_decompress(decoded.data(), decoded.size() * 4, in.data(), in.size()) !=
                decoded.size() * 4) {
            return false;
        }
        words = std::move(decoded);
        return true;
    }

    // Signed distance to nearest road/stream in island SW-origin metres [0, 40960).
    // Returns up to 10 m outside road edges.
    enum class Feature { all, roads, streams };
    double clearance(int region, double x, double y, Feature type = Feature::all) const {
        if (words.size() < roots || unsigned(region) > 1 ||
            !(x >= 0 && x < 40960 && y >= 0 && y < 40960)) {
            return 10.;
        }
        unsigned u = unsigned(x) >> 5, v = unsigned(y) >> 5;
        uint32_t page = words[(unsigned(region) * rootSide + (v >> 2)) * rootSide + (u >> 2)];
        unsigned cell = (v & 3) * 4 + (u & 3);
        if (!(page & (65536u << cell))) {
            return 10.;
        }
        uint32_t header = words[roots + (page & 65535u) * 16 + cell];
        size_t base = size_t(header >> 8) * 2;
        unsigned count = header & 255u;
        if (base + size_t(count) * 2 > words.size()) {
            return 10.;
        }
        double lx = (x - 32. * u + 16.) * 32.;
        double ly = (y - 32. * v + 16.) * 32.;
        double gap = 10. * 32.;
        for (unsigned i = 0; i < count; ++i) {
            uint32_t a = words[base + 2 * i], b = words[base + 2 * i + 1];
            bool stream = (a & b) >> 31;
            if (type == (stream ? Feature::roads : Feature::streams)) {
                continue;
            }
            double ax = a & 2047u, ay = (a >> 11) & 2047u;
            double dx = double(b & 2047u) - ax, dy = double((b >> 11) & 2047u) - ay;
            double len2 = dx * dx + dy * dy;
            if (len2 < 1e-6) {
                continue;
            }
            double rx = lx - ax, ry = ly - ay;
            double t = std::clamp((rx * dx + ry * dy) / len2, 0., 1.);
            rx -= t * dx;
            ry -= t * dy;
            gap = std::min(gap, std::sqrt(rx * rx + ry * ry) - ((a >> 22) & 255u) * .8);
        }
        return gap * (1. / 32.);
    }
};

struct RoadSeg {
    double ax, ay, bx, by; // island centre-relative metres [-20480, 20480]
    double length, radius;
    uint8_t kind;
};

std::vector<RoadSeg> extractRoads(const LaneData &lanes, int region) {
    std::vector<RoadSeg> result;
    if (lanes.words.size() < LaneData::roots || unsigned(region) > 1) {
        return result;
    }
    struct KeySeg {
        uint64_t a, b;
        uint8_t kind;
        uint8_t radCode;
        bool operator<(const KeySeg &o) const {
            return a != o.a ? a < o.a : (b != o.b ? b < o.b : kind < o.kind);
        }
    };
    std::vector<KeySeg> raw;
    raw.reserve(140000);
    for (uint32_t py = 0; py < LaneData::rootSide; ++py) {
        for (uint32_t px = 0; px < LaneData::rootSide; ++px) {
            uint32_t entry =
                lanes.words[(uint32_t(region) * LaneData::rootSide + py) * LaneData::rootSide + px];
            if (!entry) {
                continue;
            }
            unsigned mask = entry >> 16;
            uint32_t pg = entry & 65535u;
            for (unsigned slot = 0; slot < 16; ++slot) {
                if (!((mask >> slot) & 1u)) {
                    continue;
                }
                uint32_t header = lanes.words[LaneData::roots + pg * 16 + slot];
                uint32_t count = header & 255u;
                size_t base = size_t(header >> 8) * 2;
                if (base + size_t(count) * 2 > lanes.words.size()) {
                    continue;
                }
                int64_t cx = int64_t(px * 4 + (slot & 3)) * 1024 - 512;
                int64_t cy = int64_t(py * 4 + (slot >> 2)) * 1024 - 512;
                for (uint32_t k = 0; k < count; ++k) {
                    uint32_t aw = lanes.words[base + 2 * k];
                    uint32_t bw = lanes.words[base + 2 * k + 1];
                    uint8_t kind = uint8_t((aw >> 30) | ((bw >> 29) & 4u));
                    if (kind >= 6) {
                        continue; // skip streams (6..7); keep footpaths (0) and roads (1..5)
                    }
                    uint32_t ax = uint32_t(cx + int64_t(aw & 2047u));
                    uint32_t ay = uint32_t(cy + int64_t((aw >> 11) & 2047u));
                    uint32_t bx = uint32_t(cx + int64_t(bw & 2047u));
                    uint32_t by = uint32_t(cy + int64_t((bw >> 11) & 2047u));
                    uint64_t ka = (uint64_t(ax) << 32) | ay;
                    uint64_t kb = (uint64_t(bx) << 32) | by;
                    if (ka == kb) {
                        continue;
                    }
                    if (ka > kb) {
                        std::swap(ka, kb);
                    }
                    raw.push_back({ka, kb, kind, uint8_t((aw >> 22) & 255u)});
                }
            }
        }
    }
    std::sort(raw.begin(), raw.end());
    result.reserve(raw.size() / 2);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (i > 0 && raw[i].a == raw[i - 1].a && raw[i].b == raw[i - 1].b) {
            continue;
        }
        double ax = double(uint32_t(raw[i].a >> 32)) * (1. / 32.) - 20480.;
        double ay = double(uint32_t(raw[i].a)) * (1. / 32.) - 20480.;
        double bx = double(uint32_t(raw[i].b >> 32)) * (1. / 32.) - 20480.;
        double by = double(uint32_t(raw[i].b)) * (1. / 32.) - 20480.;
        double len = std::hypot(bx - ax, by - ay);
        if (len < 0.5) {
            continue;
        }
        result.push_back({ax, ay, bx, by, len, raw[i].radCode * .025, raw[i].kind});
    }
    return result;
}

// Self-contained Sentinel-2 vegetation/canopy/snow/reflectance loader for Norwegian islands.
struct VegGrid {
    std::vector<uint16_t> cells;

    bool load(Region id) {
        cells.clear();
        const char *path = id == Region::fjord   ? "assets/fjord.veg"
                           : id == Region::olden ? "assets/olden.veg"
                                                 : nullptr;
        if (!path) {
            return false;
        }
        auto close = [](FILE *f) { std::fclose(f); };
        std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
        if (!f || std::fseek(f.get(), 0, SEEK_END)) {
            return false;
        }
        long bytes = std::ftell(f.get());
        std::rewind(f.get());
        if (bytes <= 0 || size_t(bytes) > ZSTD_compressBound(gridArea * 2)) {
            return false;
        }
        std::vector<uint8_t> in(static_cast<size_t>(bytes));
        std::vector<uint16_t> out(gridArea);
        if (std::fread(in.data(), 1, in.size(), f.get()) != in.size() ||
            ZSTD_decompress(out.data(), gridArea * 2, in.data(), in.size()) != gridArea * 2) {
            return false;
        }
        cells = std::move(out);
        return true;
    }

    uint16_t atCell(int tx, int ty) const {
        if (cells.empty()) {
            return 0;
        }
        tx = std::clamp(tx, 0, gridSide - 1);
        ty = std::clamp(ty, 0, gridSide - 1);
        return cells[size_t(ty) * gridSide + size_t(tx)];
    }

    // Matches engine/crowns-pages.cpp tree generation threshold exactly.
    bool cellHasTrees(int tx, int ty) const {
        uint16_t v = atCell(tx, ty);
        return (v >> 12) > 0 && ((v >> 4) & 15u) >= 7u;
    }

    unsigned snowAt(int tx, int ty) const { return (atCell(tx, ty) >> 8) & 15u; }

    unsigned reflAt(double ex, double ny) const {
        int tx = int(std::floor((ex + 20480.) * .1));
        int ty = int(std::floor((ny + 20480.) * .1));
        return atCell(tx, ty) & 15u;
    }

    bool pointTreeFree(double ex, double ny, double margin = 4.0) const {
        if (cells.empty()) {
            return true;
        }
        int x0 = int(std::floor((ex + 20480. - margin) * .1));
        int x1 = int(std::floor((ex + 20480. + margin) * .1));
        int y0 = int(std::floor((ny + 20480. - margin) * .1));
        int y1 = int(std::floor((ny + 20480. + margin) * .1));
        for (int ty = y0; ty <= y1; ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                if (cellHasTrees(tx, ty) || snowAt(tx, ty) > 2u) {
                    return false;
                }
            }
        }
        return true;
    }

    bool footprintTreeFree(double ex, double ny, double ux, double uy, double a, double b,
                           double margin = 4.2) const {
        if (cells.empty()) {
            return true;
        }
        double rx = std::abs(ux) * a + std::abs(uy) * b + margin;
        double ry = std::abs(uy) * a + std::abs(ux) * b + margin;
        int x0 = int(std::floor((ex + 20480. - rx) * .1));
        int x1 = int(std::floor((ex + 20480. + rx) * .1));
        int y0 = int(std::floor((ny + 20480. - ry) * .1));
        int y1 = int(std::floor((ny + 20480. + ry) * .1));
        for (int ty = y0; ty <= y1; ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                if (cellHasTrees(tx, ty) || snowAt(tx, ty) > 2u) {
                    return false;
                }
            }
        }
        return true;
    }
};

// Surveyed Olden canopy crown avoidance inside Olden's [2800..6896, 1000..5096] LiDAR zone.
struct SurveyedCrowns {
    static constexpr double west = 2800., south = 1000., span = 4096.;
    static constexpr int grid = 128; // 32 m bins
    std::vector<uint32_t> offsets;
    std::vector<Crown> items;

    bool load() {
        offsets.clear();
        items.clear();
        auto close = [](FILE *f) { std::fclose(f); };
        std::unique_ptr<FILE, decltype(close)> f(std::fopen("assets/olden.efc", "rb"), close);
        if (!f) {
            return false;
        }
        crown_file::Header hdr{};
        if (std::fread(&hdr, sizeof hdr, 1, f.get()) != 1 ||
            hdr.magic != crown_file::Header{}.magic || !hdr.count || hdr.count > gridArea) {
            return false;
        }
        std::vector<Crown> raw(hdr.count);
        if (std::fread(raw.data(), sizeof(Crown), raw.size(), f.get()) != raw.size()) {
            return false;
        }
        offsets.assign(grid * grid + 1, 0);
        for (auto c : raw) {
            int bx = std::min(grid - 1, int(c.x) >> 9);
            int by = std::min(grid - 1, int(c.y) >> 9);
            ++offsets[size_t(by * grid + bx + 1)];
        }
        for (size_t i = 1; i < offsets.size(); ++i) {
            offsets[i] += offsets[i - 1];
        }
        items.resize(raw.size());
        auto cursor = offsets;
        for (auto c : raw) {
            int bx = std::min(grid - 1, int(c.x) >> 9);
            int by = std::min(grid - 1, int(c.y) >> 9);
            items[cursor[size_t(by * grid + bx)]++] = c;
        }
        return true;
    }

    bool footprintClear(double ex, double ny, double radius) const {
        if (items.empty()) {
            return true;
        }
        double lx = ex - west, ly = ny - south;
        if (lx + radius + 10. < 0. || lx - radius - 10. > span || ly + radius + 10. < 0. ||
            ly - radius - 10. > span) {
            return true;
        }
        double r = radius + 8.;
        int x0 = std::clamp(int(std::floor((lx - r) / 32.)), 0, grid - 1);
        int x1 = std::clamp(int(std::floor((lx + r) / 32.)), 0, grid - 1);
        int y0 = std::clamp(int(std::floor((ly - r) / 32.)), 0, grid - 1);
        int y1 = std::clamp(int(std::floor((ly + r) / 32.)), 0, grid - 1);
        for (int by = y0; by <= y1; ++by) {
            for (int bx = x0; bx <= x1; ++bx) {
                uint32_t begin = offsets[size_t(by * grid + bx)];
                uint32_t end = offsets[size_t(by * grid + bx + 1)];
                for (uint32_t i = begin; i < end; ++i) {
                    const auto &c = items[i];
                    double cx = (c.x + .5) * (1. / 16.);
                    double cy = (c.y + .5) * (1. / 16.);
                    double gap = radius + c.radius * (1. / 32.) + 2.5;
                    double dx = lx - cx, dy = ly - cy;
                    if (dx * dx + dy * dy < gap * gap) {
                        return false;
                    }
                }
            }
        }
        return true;
    }
};

struct RegionalCover {
    static constexpr int side = 2048;
    std::vector<uint8_t> data; // R8G8

    bool load(Region id) {
        data.clear();
        const char *path = id == Region::skye     ? "assets/regional-skye.zst"
                           : id == Region::tundra ? "assets/regional-tundra.zst"
                                                  : nullptr;
        if (!path) {
            return false;
        }
        auto close = [](FILE *f) { std::fclose(f); };
        std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
        if (!f || std::fseek(f.get(), 0, SEEK_END)) {
            return false;
        }
        long bytes = std::ftell(f.get());
        std::rewind(f.get());
        constexpr size_t expected = size_t(side) * side * 2;
        if (bytes <= 0 || size_t(bytes) > ZSTD_compressBound(expected)) {
            return false;
        }
        std::vector<uint8_t> in(static_cast<size_t>(bytes));
        std::vector<uint8_t> out(expected);
        if (std::fread(in.data(), 1, in.size(), f.get()) != in.size() ||
            ZSTD_decompress(out.data(), expected, in.data(), in.size()) != expected) {
            return false;
        }
        data = std::move(out);
        return true;
    }

    std::pair<uint8_t, uint8_t> sample(double ex, double ny) const {
        if (data.empty()) {
            return {128, 128};
        }
        int x = std::clamp(int(std::floor((ex + 20485.) * (side / 40960.))), 0, side - 1);
        int y = std::clamp(int(std::floor((ny + 20485.) * (side / 40960.))), 0, side - 1);
        size_t idx = (size_t(y) * side + size_t(x)) * 2;
        return {data[idx], data[idx + 1]};
    }
};

struct PlacedBox {
    double x, y, ux, uy, a, b;
    bool boat{};
};

// Fast 2D spatial hash with exact SAT oriented-box separation.
struct Occupancy {
    static constexpr double cellSize = 32.;
    std::vector<PlacedBox> boxes;
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;

    static uint64_t key(int cx, int cy) {
        return (uint64_t(uint32_t(cx + 2048)) << 32) | uint32_t(cy + 2048);
    }

    void add(const PlacedBox &box) {
        uint32_t idx = uint32_t(boxes.size());
        boxes.push_back(box);
        double r = std::hypot(box.a, box.b) + 2.;
        int x0 = int(std::floor((box.x - r) / cellSize));
        int x1 = int(std::floor((box.x + r) / cellSize));
        int y0 = int(std::floor((box.y - r) / cellSize));
        int y1 = int(std::floor((box.y + r) / cellSize));
        for (int cy = y0; cy <= y1; ++cy) {
            for (int cx = x0; cx <= x1; ++cx) {
                grid[key(cx, cy)].push_back(idx);
            }
        }
    }

    static bool satOverlap(const PlacedBox &p, const PlacedBox &q, double pad) {
        double dx = q.x - p.x, dy = q.y - p.y;
        double maxR = p.a + p.b + q.a + q.b + pad;
        if (dx * dx + dy * dy > maxR * maxR) {
            return false;
        }
        auto separated = [&](double ax, double ay) {
            double proj = std::abs(dx * ax + dy * ay);
            double rp = p.a * std::abs(p.ux * ax + p.uy * ay) +
                        p.b * std::abs(-p.uy * ax + p.ux * ay);
            double rq = q.a * std::abs(q.ux * ax + q.uy * ay) +
                        q.b * std::abs(-q.uy * ax + q.ux * ay);
            return proj > rp + rq + pad;
        };
        return !(separated(p.ux, p.uy) || separated(-p.uy, p.ux) || separated(q.ux, q.uy) ||
                 separated(-q.uy, q.ux));
    }

    bool overlaps(const PlacedBox &cand, double pad) const {
        double r = std::hypot(cand.a, cand.b) + pad + 20.;
        int x0 = int(std::floor((cand.x - r) / cellSize));
        int x1 = int(std::floor((cand.x + r) / cellSize));
        int y0 = int(std::floor((cand.y - r) / cellSize));
        int y1 = int(std::floor((cand.y + r) / cellSize));
        for (int cy = y0; cy <= y1; ++cy) {
            for (int cx = x0; cx <= x1; ++cx) {
                auto it = grid.find(key(cx, cy));
                if (it == grid.end()) {
                    continue;
                }
                for (uint32_t idx : it->second) {
                    if (satOverlap(cand, boxes[idx], pad)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }
};

struct PointSpacing {
    double cell;
    std::unordered_map<uint64_t, std::vector<std::pair<double, double>>> bins;

    explicit PointSpacing(double c) : cell(c) {}

    static uint64_t key(int x, int y) {
        return (uint64_t(uint32_t(x + 65536)) << 32) | uint32_t(y + 65536);
    }

    bool near(double x, double y, double minDist) const {
        int rad = int(std::ceil(minDist / cell));
        int gx = int(std::floor(x / cell)), gy = int(std::floor(y / cell));
        double d2 = minDist * minDist;
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                auto it = bins.find(key(gx + dx, gy + dy));
                if (it == bins.end()) {
                    continue;
                }
                for (auto [px, py] : it->second) {
                    double rx = x - px, ry = y - py;
                    if (rx * rx + ry * ry < d2) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    void add(double x, double y) {
        bins[key(int(std::floor(x / cell)), int(std::floor(y / cell)))].emplace_back(x, y);
    }
};

// Terrain, water, road, tree and footing validation context for one region tile.
struct SiteValidator {
    const Terrain &field;
    const ContactLakes *lakes;
    const LaneData *lanes;
    const VegGrid *veg;
    const SurveyedCrowns *crowns;
    Region region;
    unsigned tileX, tileY;
    Point centre;
    uint8_t style;
    Occupancy occupied;
    std::vector<Villages::Building> &roofs;
    std::vector<village::Enclosure> *boxes;
    std::vector<village::TreadCurve> &stairs;

    bool inOldenSurveyCore(double ex, double ny) const {
        return region == Region::olden && ex >= 3840. && ex <= 6690. && ny >= 1990. && ny <= 5110.;
    }

    bool isWaterVertex(int gx, int gy) const {
        if (gx < 2 || gy < 2 || gx >= gridSide - 2 || gy >= gridSide - 2) {
            return true;
        }
        int ax = int(tileX) * gridSide + gx;
        int ay = int(tileY) * gridSide + gy;
        if (lakes && lakes->guard(ax, ay) != 0) {
            return true;
        }
        uint16_t c = field.values[size_t(ay) * field.width + size_t(ax)];
        if (c <= 2050) {
            return true; // sea / Oldevatnet (<= +0.125 m)
        }
        // Fast flat-lake plateau detector (matches lanes.cpp TileWater lake seed).
        auto at = [&](int dx, int dy) {
            return field.values[size_t(ay + dy) * field.width + size_t(ax + dx)];
        };
        if (at(-1, 0) == c && at(1, 0) == c && at(0, -1) == c && at(0, 1) == c &&
            at(-1, -1) == c && at(1, -1) == c && at(-1, 1) == c && at(1, 1) == c &&
            (at(-2, 0) == c || at(2, 0) == c || at(0, -2) == c || at(0, 2) == c)) {
            return true;
        }
        return false;
    }

    bool isWetPoint(double ex, double ny, double margin = 12.) const {
        int x0 = int(std::floor((ex + 20480. - margin) / gridStep));
        int x1 = int(std::ceil((ex + 20480. + margin) / gridStep));
        int y0 = int(std::floor((ny + 20480. - margin) / gridStep));
        int y1 = int(std::ceil((ny + 20480. + margin) / gridStep));
        for (int gy = y0; gy <= y1; ++gy) {
            for (int gx = x0; gx <= x1; ++gx) {
                if (isWaterVertex(gx, gy)) {
                    return true;
                }
            }
        }
        return false;
    }

    double elev(double ex, double ny) const {
        return field.elevation(centre.x + ex, centre.y + ny);
    }

    double exactGround(double ex, double ny) const {
        return std::max(
            0., erosion::ground(field, centre.x + ex, centre.y + ny, {}, .25).height);
    }

    double slopeMag(double ex, double ny, double radius = 12.) const {
        V3 g = field.gradient(centre.x + ex, centre.y + ny, radius);
        return std::hypot(g.x, g.y);
    }

    bool roadAndStreamClear(double ex, double ny, double ux, double uy, double a, double b,
                            Use use, double minRoadGap) const {
        if (!lanes || unsigned(region) > 1) {
            return true;
        }
        int reg = int(region);
        double vx = -uy, vy = ux;
        auto checkPt = [&](double px, double py, double req) {
            return lanes->clearance(reg, px + 20480., py + 20480.) >= req;
        };
        if (!checkPt(ex, ny, minRoadGap)) {
            return false;
        }
        // Sample perimeter corners and mid-edges.
        for (double sx : {-1., 0., 1.}) {
            for (double sy : {-1., 0., 1.}) {
                if (sx == 0. && sy == 0.) {
                    continue;
                }
                double px = ex + ux * (sx * a) + vx * (sy * b);
                double py = ny + uy * (sx * a) + vy * (sy * b);
                if (!checkPt(px, py, minRoadGap)) {
                    return false;
                }
            }
        }
        // Check entrance / stairs or vehicle door apron clearance.
        bool home = use == Use::home || use == Use::cabin;
        if (home) {
            double px = ex - vx * (b + 2.6);
            double py = ny - vy * (b + 2.6);
            if (!checkPt(px, py, minRoadGap + 0.8)) {
                return false;
            }
        } else {
            double px = ex + ux * (a + 1.4);
            double py = ny + uy * (a + 1.4);
            if (!checkPt(px, py, minRoadGap)) {
                return false;
            }
        }
        return true;
    }

    bool tryPlace(double ex, double ny, double angle, double lengthM, double widthM, double eaveM,
                  double riseM, Use use, uint8_t variant, double minNeighborGap = 5.0,
                  double minRoadGap = 2.8) {
        if (std::abs(ex) > 20050. || std::abs(ny) > 20050.) {
            return false;
        }
        if (inOldenSurveyCore(ex, ny)) {
            return false;
        }
        Roof r{};
        r.east = int32_t(std::lround(ex * 64.));
        r.north = int32_t(std::lround(ny * 64.));
        double wrapped = std::fmod(angle, 2. * pi);
        if (wrapped < 0.) {
            wrapped += 2. * pi;
        }
        r.turn = uint16_t(std::lround(wrapped * (32768. / pi))) & 65535u;
        r.length = uint8_t(std::clamp(int(std::lround(lengthM * 4.)), 16, 120));
        r.width = uint8_t(std::clamp(int(std::lround(widthM * 4.)), 12, 80));
        r.eave = uint8_t(std::clamp(int(std::lround(eaveM * 16.)), 24, 140));
        r.rise = uint8_t(std::clamp(int(std::lround(riseM * 16.)), 6, int(r.width) * 2));
        r.use = use;
        r.variant = variant;
        if (!r.valid()) {
            return false;
        }
        double qx = r.east / 64., qy = r.north / 64.;
        double qa = r.turn * (pi / 32768.);
        double ux = std::cos(qa), uy = std::sin(qa);
        double vx = -uy, vy = ux;
        double a = r.length * .125, b = r.width * .125;
        double eave = r.eave / 16.;
        bool isBoat = use == Use::boat;

        PlacedBox cand{qx, qy, ux, uy, a + (use == Use::home ? 0.5 : 0.), b + (use == Use::home ? 1.5 : 0.), isBoat};
        if (occupied.overlaps(cand, minNeighborGap)) {
            return false;
        }
        if (!roadAndStreamClear(qx, qy, ux, uy, a, b, use, minRoadGap)) {
            return false;
        }
        if (veg && !veg->footprintTreeFree(qx, qy, ux, uy, a, b, 2.4)) {
            return false;
        }
        if (crowns && !crowns->footprintClear(qx, qy, std::hypot(a, b))) {
            return false;
        }

        // Strict dry-ground and slope checks.
        double rad = std::hypot(a, b);
        if (!isBoat) {
            if (isWetPoint(qx, qy, rad + 5.5)) {
                return false;
            }
        } else {
            // Boathouses sit cleanly on dry shoreline banks, allowing water beyond the front doors.
            double backX = qx - ux * (a * .45), backY = qy - uy * (a * .45);
            if (elev(qx, qy) < 0.50 || elev(backX, backY) < 0.70) {
                return false;
            }
            if (isWetPoint(backX, backY, 3.5)) {
                return false;
            }
        }
        double grad = slopeMag(qx, qy, 12.);
        double maxGrad = isBoat ? 0.24 : (use == Use::cabin ? 0.34 : 0.30);
        if (grad > maxGrad) {
            return false;
        }
        double zMin = 1e9, zMax = -1e9;
        for (double sx : {-1., 0., 1.}) {
            for (double sy : {-1., 0., 1.}) {
                double z = elev(qx + ux * (sx * a) + vx * (sy * b),
                                qy + uy * (sx * a) + vy * (sy * b));
                zMin = std::min(zMin, z);
                zMax = std::max(zMax, z);
            }
        }
        if (zMin < (isBoat ? 0.25 : 0.70)) {
            return false;
        }
        double maxRelief = isBoat ? 1.8 : (use == Use::cabin ? 2.7 : 3.4);
        if (zMax - zMin > maxRelief) {
            return false;
        }

        // Guard against sheer vertical cliff brinks whose 74 m terrain drop exceeds
        // the 5-bit concentric shadow envelope limit ((31/3.5)^2 = 78.4 m).
        {
            V3 g15 = field.gradient(centre.x + qx, centre.y + qy, 15.);
            double gx15 = std::clamp(g15.x, -1., 1.), gy15 = std::clamp(g15.y, -1., 1.);
            double z0 = elev(qx, qy);
            for (double rr : {28., 52., 76.}) {
                for (int k = 0; k < 8; ++k) {
                    double ca = k * (pi * .25);
                    double dx = std::cos(ca) * rr, dy = std::sin(ca) * rr;
                    double dz = elev(qx + dx, qy + dy) - z0 - (dx * gx15 + dy * gy15);
                    if (std::abs(dz) > 68.) {
                        return false;
                    }
                }
            }
        }

        // Exact footing verification: guarantee zero floating foundations, zero buried upper walls,
        // and stair descent well within 8-bit quantization limits.
        Point p = centre + V3{qx, qy, 0.};
        V3 uVec{ux, uy, 0.}, vVec{vx, vy, 0.};
        auto foundation = village::footing(field, lakes, p, uVec, vVec, a, b, eave, use);
        double maxSkirt = isBoat ? 3.0 : (use == Use::cabin ? 4.6 : 5.6);
        if (foundation.skirt > maxSkirt || std::abs(foundation.sill) > 2.6) {
            return false;
        }
        if (foundation.anchor - field.ground(p) > 2.1) {
            return false;
        }
        bool hasLanding = (use == Use::home || use == Use::cabin) && a >= 2.64 && eave >= 1.97;
        if (hasLanding) {
            if (eave - foundation.sill < 1.94) {
                return false;
            }
            for (double d : foundation.descent) {
                if (d < 0. || d > 1.82) {
                    return false;
                }
            }
        }

        occupied.add({qx, qy, ux, uy, a, b, isBoat});
        roofs.push_back(placeRoof(field, centre, r, lakes, stairs, style));
        if (boxes) {
            village::enclose(*boxes, r, int(region));
        }
        return true;
    }
};

// A residential court is constrained by its access, usable slope and
// programme. The house faces the gate. The service gable turns back
// towards the shared yard. Failure to fit a building leaves open land.
int placeFarmstead(SiteValidator &sv, double roadX, double roadY, double tx, double ty,
                   double sideSign, double roadRadius, Rng &rng,
                   std::vector<Villages::Prop> *propsOut, PointSpacing *fenceSpacing,
                   double requestedSetback = 0., bool croft = false, bool compact = false) {
    double ux = tx * sideSign, uy = ty * sideSign;
    double nx = -uy, ny = ux;
    double baseAngle = std::atan2(uy, ux);
    double setback = requestedSetback > 0. ? requestedSetback : roadRadius + rng.range(14., 32.);
    double hx = roadX + nx * setback, hy = roadY + ny * setback;
    auto gradient = sv.field.gradient(sv.centre.x + hx, sv.centre.y + hy, 11.);
    double contour = std::atan2(gradient.x, -gradient.y);
    double influence = std::clamp(std::hypot(gradient.x, gradient.y) * 4., 0., .75);
    double yaw = baseAngle +
                 influence * std::clamp(std::remainder(contour - baseAngle, pi), -.72, .72) +
                 rng.range(-.16, .16);
    double houseL = croft ? rng.range(6.7, 10.8) : rng.range(9.4, 15.6);
    double houseW = croft ? rng.range(4.5, 6.6) : rng.range(6.7, 9.6);
    double houseE = croft ? rng.range(2.2, 3.3) : rng.range(3.2, 5.4);
    double houseR = houseW * rng.range(.26, .39);
    if (!sv.tryPlace(hx, hy, yaw, houseL, houseW, houseE, houseR, croft ? Use::cabin : Use::home,
                     uint8_t(rng.next()), 6., 3.)) {
        return 0;
    }
    int placed = 1;
    double side = rng.next() & 1u ? 1. : -1.;
    bool working = !compact && !croft;
    if (rng.uniform() < (working ? .91 : .58)) {
        double length = working ? rng.range(13., 22.) : rng.range(5.5, 9.);
        double width = working ? rng.range(8., 11.5) : rng.range(4.3, 6.5);
        double eave = working ? rng.range(3.4, 5.7) : rng.range(2.2, 3.1);
        double rise = width * rng.range(.24, .37);
        // A narrow plot favours a transverse wing. A broad one can open its
        // service gable across the yard. Keep a truck turning circle clear.
        bool endOn = rng.uniform() < (setback > 24. ? .54 : .24);
        double lateral = .5 * (houseL + (endOn ? width : length)) + rng.range(5.6, 14.);
        double along = rng.range(-.17, .17);
        double advance =
            std::min(setback - roadRadius - .5 * (endOn ? length : width) - 3., rng.range(3., 11.));
        for (int attempt = 0; attempt < 3; attempt++) {
            double back = attempt == 1 ? -rng.range(4., 11.) : advance;
            double offset = lateral * side;
            double angle = endOn ? yaw - .5 * pi + along : baseAngle + (side > 0 ? pi : 0.) + along;
            if (sv.tryPlace(hx + offset * ux - back * nx, hy + offset * uy - back * ny, angle,
                            length, width, eave, rise, working ? Use::barn : Use::store,
                            uint8_t(rng.next()), 4.8, 3.)) {
                ++placed;
                break;
            }
            if (attempt == 1) {
                side = -side;
            }
        }
    }
    if (working && rng.uniform() < .61) {
        double width = rng.range(4.1, 6.4);
        double shift = -side * rng.range(15., 22.);
        double depth = rng.range(4., 13.);
        double turn = rng.uniform() < .55 ? -.5 * pi : (side < 0. ? pi : 0.);
        double angle = yaw + turn + rng.range(-.1, .1);
        double length = rng.range(5.6, 9.2);
        double eave = rng.range(2.2, 3.1);
        double rise = width * rng.range(.24, .35);
        if (sv.tryPlace(hx + ux * shift + nx * depth, hy + uy * shift + ny * depth, angle, length,
                        width, eave, rise, Use::store, uint8_t(rng.next()), 4.2, 2.8)) {
            ++placed;
        }
    }

    // Add a short roadside timber pasture fence bordering the farmstead meadow.
    if (placed > 0 && propsOut && fenceSpacing && !fenceSpacing->near(roadX, roadY, 55.)) {
        double fenceOff = roadRadius + 3.1;
        uint32_t fAxis = snorm(tx) | (snorm(ty) << 16);
        Rng fence(rng.s ^ 0x8741b358u);
        int segs = fence.randint(3, 5);
        bool addedAny = false;
        for (int s = -segs / 2; s <= segs / 2; ++s) {
            if (s == 0) {
                continue; // six-metre gate centred on the drive
            }
            double fx = roadX + nx * fenceOff + tx * (s * 6.0);
            double fy = roadY + ny * fenceOff + ty * (s * 6.0);
            if (sv.inOldenSurveyCore(fx, fy) || sv.isWetPoint(fx, fy, 4.0) ||
                sv.slopeMag(fx, fy, 8.) > 0.20) {
                continue;
            }
            if (sv.lanes &&
                sv.lanes->clearance(int(sv.region), fx + 20480., fy + 20480.) < 1.3) {
                continue;
            }
            if (sv.occupied.overlaps({fx, fy, tx, ty, 3.0, 0.5, false}, 1.5)) {
                continue;
            }
            double z0 = sv.exactGround(fx - tx * 3.0, fy - ty * 3.0);
            double z1 = sv.exactGround(fx + tx * 3.0, fy + ty * 3.0);
            double zm = sv.exactGround(fx, fy);
            if (z0 < 0.6 || z1 < 0.6 || std::abs(z1 - z0) > 1.35) {
                continue;
            }
            Point anchor = sv.centre + V3{fx, fy, std::min(zm, 0.5 * (z0 + z1))};
            propsOut->push_back({anchor, fAxis, 3u, float((z1 - z0) / 6.0), 820.f * 820.f});
            addedAny = true;
        }
        if (addedAny) {
            fenceSpacing->add(roadX, roadY);
        }
    }
    return placed;
}

// Candidate sites belong to the land, not to the road tessellation. Resolve
// their nearest continuous access and rank by slope, climb and neighbourhood.
// The same parcel can be considered by two hubs. Its seed and programme
// stay fixed, and the shared spacing index prevents duplicate occupancy.
struct Frontage {
    double x, y, gateX, gateY, radius, distance, priority;
    uint32_t seed;
};

int growNeighbourhood(SiteValidator &sv, const std::vector<RoadSeg> &segments,
                      const std::vector<uint32_t> &local, double cx, double cy, double reach,
                      PointSpacing &occupied) {
    if (local.empty()) {
        return 0;
    }
    constexpr double pitch = 31.;
    std::vector<Frontage> sites;
    double roadLength = 0.;
    for (auto id : local) {
        roadLength += segments[id].length;
    }
    auto density = std::clamp((roadLength / reach - 4.) / 7., 0., 1.);
    for (int y = int(std::floor((cy - reach) / pitch)); y <= int(std::floor((cy + reach) / pitch));
         ++y) {
        for (int x = int(std::floor((cx - reach) / pitch));
             x <= int(std::floor((cx + reach) / pitch)); ++x) {
            uint32_t seed = hash2(x, y, unsigned(sv.region) + 1743);
            Rng rng(seed);
            double px = pitch * (x + rng.uniform()), py = pitch * (y + rng.uniform());
            double inner = std::hypot(px - cx, py - cy) / reach;
            if (inner > 1. || sv.inOldenSurveyCore(px, py)) {
                continue;
            }
            double best = 46. * 46., gx = 0., gy = 0., width = 0.;
            for (auto id : local) {
                const auto &s = segments[id];
                double dx = s.bx - s.ax, dy = s.by - s.ay;
                double t = std::clamp(((px - s.ax) * dx + (py - s.ay) * dy) / (s.length * s.length),
                                      0., 1.);
                double kx = s.ax + t * dx, ky = s.ay + t * dy;
                double q = (kx - px) * (kx - px) + (ky - py) * (ky - py);
                if (q < best) {
                    best = q;
                    gx = kx;
                    gy = ky;
                    width = s.radius;
                }
            }
            double d = std::sqrt(best);
            if (!width || d < width + 10. || sv.isWetPoint(px, py, 9.)) {
                continue;
            }
            double slope = sv.slopeMag(px, py, 14.);
            if (slope > .29 || (sv.veg && !sv.veg->pointTreeFree(px, py, 6.))) {
                continue;
            }
            double grade = std::abs(sv.elev(px, py) - sv.elev(gx, gy)) / d;
            if (grade > .23 || sv.isWetPoint((px + gx) * .5, (py + gy) * .5, 1.)) {
                continue;
            }
            double cost = 1.25 * inner + 2.4 * slope + 3.5 * grade + .006 * d + rng.uniform();
            sites.push_back({px, py, gx, gy, width, d, cost, seed});
        }
    }
    std::sort(sites.begin(), sites.end(), [](auto &a, auto &b) {
        return a.priority != b.priority ? a.priority < b.priority : a.seed < b.seed;
    });
    int total = 0;
    for (const auto &s : sites) {
        Rng rng(s.seed ^ 0x9533b271u);
        double d = s.distance;
        double spacing = rng.range(58., 101.) * (1. - .39 * density);
        if (occupied.near(s.x, s.y, spacing) || occupied.near(s.gateX, s.gateY, .62 * spacing)) {
            continue;
        }
        double tx = (s.y - s.gateY) / d, ty = (s.gateX - s.x) / d;
        bool croft = rng.uniform() < .22;
        bool compact = rng.uniform() < .28 + .47 * density;
        int n = placeFarmstead(sv, s.gateX, s.gateY, tx, ty, 1., s.radius, rng, nullptr, nullptr, d,
                               croft, compact);
        if (n) {
            occupied.add(s.x, s.y);
            total += n;
        }
    }
    return total;
}

// Create plausible field nuclei on open land accessible from the house.
// Each side of the farm is evaluated independently. The final boundaries
// arise where the directional cost of reaching neighbouring nuclei is equal.
void growFields(const SiteValidator &sv, std::vector<village::Meadow> &out) {
    PointSpacing fields(72.);
    int region = int(sv.region);
    auto usable = [&](V3 p) {
        if (std::abs(p.x) > 20250. || std::abs(p.y) > 20250. || sv.inOldenSurveyCore(p.x, p.y) ||
            sv.elev(p.x, p.y) > 550. || sv.isWetPoint(p.x, p.y, 1.) ||
            sv.slopeMag(p.x, p.y, 12.) > .34) {
            return false;
        }
        if (!sv.veg) {
            return true;
        }
        int x = int((p.x + 20480.) / 10.), y = int((p.y + 20480.) / 10.);
        auto c = sv.veg->atCell(x, y);
        return (c >> 12) <= 2 && ((c >> 8) & 15) < 3 && ((c >> 4) & 15) >= 6;
    };
    auto sow = [&](V3 p, double angle, double a, double b, double cut, Rng &rng) {
        // Fresh growth, heading grass, and cut stubble. The phase controls
        // changes in both reflectance and the strength of the mowing grain.
        V3 green{.035, .064, .013}, ripe{.069, .086, .021}, hay{.092, .081, .033};
        V3 rgb = green + (ripe - green) * std::min(1., cut * 1.41) +
                 (hay - ripe) * std::max(0., cut * 3.44 - 2.44);
        rgb *= rng.range(.77, 1.14);
        auto u8 = [](double x) { return uint32_t(std::lround(255. * std::clamp(x, 0., 1.))); };
        uint32_t tone =
            u8(rgb.x * 5.) | (u8(rgb.y * 5.) << 8) | (u8(rgb.z * 5.) << 16) | (u8(cut) << 24);
        out.push_back({p.x, p.y, angle, a, b, tone, region});
        fields.add(p.x, p.y);
    };
    for (auto &q : *sv.boxes) {
        if (q.flag != 1 || q.region != region || sv.inOldenSurveyCore(q.x, q.y)) {
            continue;
        }
        V3 u{std::cos(q.angle), std::sin(q.angle)}, v = cross(zenith, u);
        V3 root = V3{q.x, q.y} + 6. * v;
        if (sv.elev(q.x, q.y) > 540.) {
            continue;
        }
        Rng rng(hash2(int(q.x * 4.), int(q.y * 4.), 10037u + region));
        double garden = rng.range(.04, .44);
        double width = rng.range(14., 29.);
        double depth = rng.range(16., 30.);
        sow(root, q.angle, width, depth, garden, rng);
        // Trace along the open valley in both directions. Stop at streams,
        // thick stands, steep breaks or an intervening cultivated plot.
        for (int side : {0, 1, -1}) {
            double offset = side == 0 ? 0. : side * rng.range(37., 94.);
            double up = side == 0 ? rng.range(43., 97.) : rng.range(-28., 90.);
            V3 delta = offset * u + up * v;
            V3 p = root + delta;
            if (fields.near(p.x, p.y, 44.) || !usable(p)) {
                continue;
            }
            int votes = 0;
            for (int j = 1; j <= 6; ++j) {
                V3 mid = root + (j / 7.) * delta;
                if (sv.isWetPoint(mid.x, mid.y, 0.) ||
                    sv.lanes->clearance(region, mid.x + 20480., mid.y + 20480.,
                                        LaneData::Feature::streams) < 2.) {
                    votes = 0;
                    break;
                }
                votes += usable(mid);
            }
            if (votes < 4) {
                continue;
            }
            V3 g = sv.field.gradient(sv.centre.x + p.x, sv.centre.y + p.y, 24.);
            double turn = std::remainder(std::atan2(g.x, -g.y) - q.angle, pi);
            double angle =
                q.angle + turn * std::clamp(length(g) * 3., .1, .89) + rng.range(-.16, .16);
            double a = rng.range(51., 114.);
            double b = rng.range(31., 65.);
            double state = rng.uniform();
            double phase = .07 + .93 * state * state;
            sow(p, angle, a, b, phase, rng);
        }
    }
}

// The planted population owns no rendering resources. It contributes
// sparse, page-local Crown records to the same immutable source as a survey.
void plantFields(SiteValidator &sv, std::span<const village::Meadow> fields, Survey &land) {
    if (fields.empty()) {
        return;
    }
    const int region = int(sv.region);
    for (auto &q : *sv.boxes) {
        if (q.flag != 4 || q.region != region) {
            continue;
        }
        sv.occupied.add({q.x, q.y, std::cos(q.angle), std::sin(q.angle), .5 * (q.length + q.width),
                         .5 * q.width});
    }
    PointSpacing roots(8.);
    auto plant = [&](V3 p, double h, double r) {
        // Quantize before validation. Only new trees may be rejected.
        int x = int(std::floor((p.x + 20480.) * 16.)), y = int(std::floor((p.y + 20480.) * 16.));
        p = {(x + .5) / 16. - 20480., (y + .5) / 16. - 20480., 0.};
        if (std::abs(p.x) > 20280. || std::abs(p.y) > 20280. ||
            (sv.region == Region::olden && p.x >= 2790. && p.x <= 6906. && p.y >= 990. &&
             p.y <= 5106.) ||
            roots.near(p.x, p.y, std::max(2.9, r * 1.41)) || sv.isWetPoint(p.x, p.y, r) ||
            sv.slopeMag(p.x, p.y, 5.) > .48 ||
            sv.lanes->clearance(region, p.x + 20480., p.y + 20480.) < std::max(1.7, r * .82) ||
            (sv.veg && !sv.veg->pointTreeFree(p.x, p.y, r + .86)) ||
            sv.occupied.overlaps({p.x, p.y, 1., 0., r, r}, .63)) {
            return;
        }
        roots.add(p.x, p.y);
        auto page = unsigned(x >> 11) + 320u * unsigned(y >> 11);
        auto key = Survey::pages * unsigned(region) + page;
        Crown tree{uint16_t(x & 2047), uint16_t(y & 2047), uint8_t(std::lround(6. * h)),
                   uint8_t(std::lround(32. * r))};
        land.planted.push_back({key, tree});
    };
    using Frame = village::FieldFrame;
    std::vector<Frame> frames;
    frames.reserve(fields.size());
    Occupancy support;
    for (auto &q : fields) {
        auto &f = frames.emplace_back(q);
        support.add({q.x, q.y, f.along.x, f.along.y, q.a, q.b});
    }
    std::vector<const Frame *> near;
    for (auto &f : frames) {
        V3 c = f.centre, u = f.along, v = f.across;
        Rng rng(hash2(int(c.x * 8.), int(c.y * 8.), 389277u + region));
        auto cluster = [&](V3 p, double size, int count) {
            for (int i = 0; i < count; ++i) {
                double a = rng.range(-pi, pi);
                double d = i == 0 ? 0. : rng.range(3.2, 9.);
                double h = std::max(3.6, size * (i == 0 ? 1. : rng.range(.42, 1.12)));
                // Open-grown crowns spread wider than closed-stand trees.
                double r = std::clamp(h * rng.range(.245, .41), 1.32, 4.9);
                plant(p + d * V3{std::cos(a), std::sin(a)}, h, r);
            }
        };
        bool garden = f.a < 30.;
        if (garden) {
            // Shade beside the house and a second group behind it. Keep
            // the steps, the service court and the road sightline free.
            int groups = rng.randint(2, 4);
            double side = rng.next() & 1u ? 1. : -1.;
            for (int i = 0; i < groups; ++i) {
                double offset = side * rng.range(9.5, 17.);
                double back = i == 0 ? rng.range(-10., 4.) : rng.range(5., 22.);
                double size = rng.range(6., 15.);
                int count = rng.randint(3, 7);
                cluster(c + u * offset + v * back, size, count);
                side = -side;
            }
        }
        if (garden && rng.uniform() < .18 && sv.slopeMag(c.x, c.y, 18.) < .14) {
            // Small orchard on part of the back slope. Stagger the
            // trees in successive rows and leave space to turn at the ends.
            double spacing = rng.range(4.8, 6.7);
            double age = rng.range(4.5, 7.8);
            int perRow = int(f.a * 1.48 / spacing);
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < perRow; ++i) {
                    if (rng.uniform() < .13) {
                        continue;
                    }
                    double x = spacing * (i - .5 * perRow + .5 * j) + rng.range(-.45, .45);
                    double y = 12. + j * spacing + rng.range(-.63, .63);
                    double h = age * rng.range(.78, 1.15);
                    double r = std::min(.51 * spacing, h * rng.range(.32, .44));
                    plant(c + x * u + y * v, h, r);
                }
            }
        }
        if (rng.uniform() < (garden ? .36 : .23)) {
            continue;
        }
        // Limit the competition search to overlapping holdings.
        near.clear();
        double radius = std::hypot(f.a, f.b);
        auto tile = [](double x) { return int(std::floor(x / Occupancy::cellSize)); };
        for (int j = tile(c.y - radius); j <= tile(c.y + radius); ++j) {
            for (int i = tile(c.x - radius); i <= tile(c.x + radius); ++i) {
                auto it = support.grid.find(Occupancy::key(i, j));
                if (it == support.grid.end()) {
                    continue;
                }
                for (uint32_t id : it->second) {
                    auto &s = frames[id];
                    if (&s != &f) {
                        near.push_back(&s);
                    }
                }
            }
        }
        std::sort(near.begin(), near.end());
        near.erase(std::unique(near.begin(), near.end()), near.end());
        int side = rng.randint(0, 3);
        V3 outward = side < 2 ? u * f.a : v * f.b;
        if (side & 1) {
            outward = -outward;
        }
        V3 parallel = side < 2 ? v * f.b : u * f.a;
        double along = rng.range(-.86, .22);
        double h = rng.range(6., 14.);
        for (int i = 0, steps = rng.randint(6, 21); i < steps && along < .93; ++i) {
            V3 edge = f.edge(outward + parallel * along, near);
            double jitter = rng.range(-1.9, 1.9);
            double height = h * rng.range(.69, 1.17);
            int members = rng.uniform() < .49 ? rng.randint(2, 5) : 1;
            if (rng.uniform() > .16) {
                cluster(edge + u * jitter, height, members);
            }
            along += rng.range(2.5, 6.4) / length(parallel);
        }
    }
}

// Plan after occupation so that a later building can never sever a route.
// A porch is anchored at the outside of its landing, a shed at its gable.
template <class PublicRoads>
void connectSites(SiteValidator &sv, PublicRoads publicRoads, std::vector<Villages::Prop> &props,
                  size_t firstProp, Villages::Access &stats) {
    auto &boxes = *sv.boxes;
    const int region = int(sv.region);
    const size_t firstLink = boxes.size();
    Occupancy links;

    struct Spur {
        V3 a, b;
    };

    std::vector<Spur> network;
    // The local visibility test includes protected steps and real buildings.
    for (const auto &q : boxes) {
        if (q.region == region && q.flag == 1) {
            sv.occupied.add(
                {q.x, q.y, std::cos(q.angle), std::sin(q.angle), q.length * .5, q.width * .5});
        }
    }
    auto append = [&](V3 a, V3 b, double radius) {
        double d = length(b - a);
        V3 mid = (a + b) * .5, u = (b - a) / d;
        links.add({mid.x, mid.y, u.x, u.y, d * .5 + radius, radius});
        boxes.push_back({mid.x, mid.y, std::atan2(u.y, u.x), d, radius * 2, 4, region});
        network.push_back({a, b});
    };
    auto price = [&](V3 a, V3 b, double radius, bool withinYard) {
        constexpr double blocked = 1.e12;
        double d = length(b - a);
        V3 mid = (a + b) * .5, u = (b - a) / d;
        if (sv.occupied.overlaps({mid.x, mid.y, u.x, u.y, d * .5, radius}, .06)) {
            return blocked;
        }
        int n = int(std::ceil(d / 2.5));
        double prev = 0., cost = 0.;
        for (int i = 0; i <= n; ++i) {
            V3 p = a + (b - a) * (double(i) / n);
            if ((withinYard && sv.lanes->clearance(region, p.x + 20480., p.y + 20480.,
                                                   LaneData::Feature::roads) < .3) ||
                sv.isWetPoint(p.x, p.y, radius) ||
                sv.lanes->clearance(region, p.x + 20480., p.y + 20480.,
                                    LaneData::Feature::streams) < radius ||
                (sv.crowns && !sv.crowns->footprintClear(p.x, p.y, radius))) {
                return blocked;
            }
            double z = sv.elev(p.x, p.y);
            if (i) {
                double grade = std::abs(z - prev) * n / d;
                if (grade > .30) {
                    return blocked;
                }
                // Clearing procedural regrowth has a cost. A whole 10 m cell
                // of fractional cover cannot locate an individual trunk.
                bool wooded = sv.veg && !sv.veg->pointTreeFree(p.x, p.y, radius);
                cost += d / n * (grade * grade * 17. + (wooded ? .53 : 0.));
            }
            prev = z;
        }
        return cost;
    };
    // Place house links first, then branch service traffic from them.
    std::vector<uint8_t> served(firstLink);
    std::vector<uint32_t> nearby;
    for (int flag : {1, 3, 0}) {
        // Once the yard network exists, try a narrower foot connection
        // for unresolved entrances. It must still be dry and unobstructed.
        bool walking = flag == 0;
        for (size_t i = 0; i < firstLink; ++i) {
            auto q = boxes[i];
            if (q.region != region || served[i] ||
                (walking ? (q.flag != 1 && q.flag != 3) : q.flag != flag)) {
                continue;
            }
            bool home = q.flag == 1;
            double radius = walking ? .52 : (home ? 1.28 : std::clamp(.19 * q.width, 1.1, 1.8));
            V3 axis{std::cos(q.angle), std::sin(q.angle), 0.};
            V3 facing = home ? cross(axis, zenith) : axis;
            V3 door = V3{q.x, q.y, 0.} + facing * (.5 * (home ? q.width : q.length));
            V3 start = door + (radius + .16) * facing;
            village::Driveway plan{start, facing, radius};
            publicRoads(plan);
            // Index only the local road branches. The order of proposals
            // stays independent of hash allocation and bucket iteration.
            nearby.clear();
            int cx = int(std::floor(start.x / Occupancy::cellSize));
            int cy = int(std::floor(start.y / Occupancy::cellSize));
            for (int j = cy - 2; j <= cy + 2; ++j) {
                for (int k = cx - 2; k <= cx + 2; ++k) {
                    auto it = links.grid.find(Occupancy::key(k, j));
                    if (it != links.grid.end()) {
                        nearby.insert(nearby.end(), it->second.begin(), it->second.end());
                    }
                }
            }
            std::sort(nearby.begin(), nearby.end());
            auto last = std::unique(nearby.begin(), nearby.end());
            for (auto it = nearby.begin(); it != last; ++it) {
                auto &link = network[*it];
                plan.offer(link.a, link.b, true, false);
            }
            auto chosen = plan.solve(price);
            if (!walking) {
                ++stats.entrances;
            }
            if (chosen.score >= 1.e10) {
                continue;
            }
            served[i] = 1;
            stats.foot += walking;
            stats.drives += !walking;
            stats.shared += chosen.shared;
            stats.bends += chosen.turns;
            append(start, chosen.bend, radius);
            if (chosen.turns) {
                append(chosen.bend, chosen.end, radius);
            }
        }
    }
    // A gate crosses a fence, so remove only the prop sections it cuts.
    props.erase(std::remove_if(props.begin() + std::ptrdiff_t(firstProp), props.end(),
                               [&](const auto &prop) {
                                   V3 p = prop.anchor - sv.centre;
                                   double ux = int16_t(prop.axis) / 32767.,
                                          uy = int16_t(prop.axis >> 16) / 32767.;
                                   return links.overlaps(
                                       {p.x, p.y, ux, uy, prop.mesh == 3 ? 3. : .25, .25}, .25);
                               }),
                props.end());
}

void generateNorwegianRegion(SiteValidator &sv, std::vector<Villages::Prop> *propsOut,
                             Villages::Access &access) {
    if (!sv.lanes) {
        return;
    }
    int reg = int(sv.region);
    size_t firstProp = propsOut ? propsOut->size() : 0;
    auto segs = extractRoads(*sv.lanes, reg);
    if (segs.empty()) {
        return;
    }

    // 1. Reconstruct road graph topology (2.5 m quantized node clustering) to detect
    // true road junctions (roadDeg >= 3), road termini (roadDeg == 1, even when a hiking
    // trail continues from behind the farm!), and pure footpath landings (roadDeg == 0, trailDeg == 1).
    struct NodeInfo {
        double sumX{}, sumY{};
        uint32_t deg{}, roadDeg{}, trailDeg{};
        uint8_t maxKind{};
        uint32_t firstSeg{}, firstRoadSeg{};
        double sumTx{}, sumTy{}, roadTx{}, roadTy{};
    };
    std::unordered_map<uint64_t, uint32_t> nodeMap;
    nodeMap.reserve(segs.size());
    std::vector<NodeInfo> nodes;
    nodes.reserve(segs.size());

    auto nodeKey = [](int qx, int qy) {
        return (uint64_t(uint32_t(qx + 32768)) << 32) | uint32_t(qy + 32768);
    };
    auto getNode = [&](double x, double y) -> uint32_t {
        int qx = int(std::lround(x * .4)); // 2.5 m grid
        int qy = int(std::lround(y * .4));
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                auto it = nodeMap.find(nodeKey(qx + dx, qy + dy));
                if (it != nodeMap.end()) {
                    const auto &n = nodes[it->second];
                    double nx = n.sumX / n.deg, ny = n.sumY / n.deg;
                    if ((nx - x) * (nx - x) + (ny - y) * (ny - y) <= 3.0 * 3.0) {
                        return it->second;
                    }
                }
            }
        }
        uint32_t id = uint32_t(nodes.size());
        nodes.push_back({});
        nodeMap[nodeKey(qx, qy)] = id;
        return id;
    };

    // Also bin road segments into 256 m spatial cells for hub expansion and density scoring.
    std::unordered_map<uint64_t, std::vector<uint32_t>> segGrid;
    segGrid.reserve(4096);
    auto cellKey256 = [](int cx, int cy) {
        return (uint64_t(uint32_t(cx + 1024)) << 32) | uint32_t(cy + 1024);
    };

    for (uint32_t i = 0; i < segs.size(); ++i) {
        const auto &s = segs[i];
        double dx = (s.bx - s.ax) / s.length, dy = (s.by - s.ay) / s.length;
        uint32_t na = getNode(s.ax, s.ay);
        uint32_t nb = getNode(s.bx, s.by);
        if (na != nb) {
            auto addEnd = [&](uint32_t id, double px, double py, double tx, double ty) {
                auto &n = nodes[id];
                if (n.deg == 0) {
                    n.firstSeg = i;
                }
                n.sumX += px;
                n.sumY += py;
                n.sumTx += tx;
                n.sumTy += ty;
                n.deg++;
                if (s.kind >= 1) {
                    if (n.roadDeg == 0) {
                        n.firstRoadSeg = i;
                    }
                    n.roadTx += tx;
                    n.roadTy += ty;
                    n.roadDeg++;
                } else {
                    n.trailDeg++;
                }
                n.maxKind = std::max(n.maxKind, s.kind);
            };
            addEnd(na, s.ax, s.ay, dx, dy);
            addEnd(nb, s.bx, s.by, -dx, -dy);
        }
        int cx = int(std::floor((0.5 * (s.ax + s.bx) + 20480.) / 256.));
        int cy = int(std::floor((0.5 * (s.ay + s.by) + 20480.) / 256.));
        segGrid[cellKey256(cx, cy)].push_back(i);
    }

    // 2. Score road junctions with Emilien-style sociability & terrain suitability.
    struct Hub {
        double x, y, score;
        uint8_t maxKind;
        uint32_t deg;
    };
    std::vector<Hub> hubs;
    hubs.reserve(1024);
    std::vector<uint32_t> deadEnds;
    deadEnds.reserve(2048);

    for (uint32_t i = 0; i < nodes.size(); ++i) {
        const auto &n = nodes[i];
        if (n.deg == 0) {
            continue;
        }
        double x = n.sumX / n.deg, y = n.sumY / n.deg;
        if (std::abs(x) > 19600. || std::abs(y) > 19600. || sv.inOldenSurveyCore(x, y)) {
            continue;
        }
        double z = sv.elev(x, y);
        if (z < 1.0 || z > 1050.) {
            continue;
        }
        if (n.roadDeg == 1 || (n.roadDeg == 0 && n.trailDeg == 1)) {
            deadEnds.push_back(i);
            continue;
        }
        if (n.roadDeg >= 3 && n.maxKind >= 2 && z < 280. && sv.slopeMag(x, y, 16.) < 0.32) {
            int cx = int(std::floor((x + 20480.) / 256.));
            int cy = int(std::floor((y + 20480.) / 256.));
            double roadLength = 0.;
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    auto it = segGrid.find(cellKey256(cx + ox, cy + oy));
                    if (it != segGrid.end()) {
                        for (uint32_t si : it->second) {
                            if (segs[si].kind >= 1) {
                                roadLength += segs[si].length;
                            }
                        }
                    }
                }
            }
            bool cleared = sv.veg ? sv.veg->pointTreeFree(x, y, 10.) : true;
            bool nearWater = z < 45. && sv.isWetPoint(x, y, 180.);
            double score = double(n.deg) * 1.4 + std::min(70., roadLength / 120.) +
                           (nearWater ? 4.5 : 0.) + (cleared ? 3.5 : 0.) +
                           (n.maxKind >= 4 ? 2.5 : 0.) + (z < 90. ? 2.0 : 0.);
            hubs.push_back({x, y, score, n.maxKind, n.deg});
        }
    }

    std::sort(hubs.begin(), hubs.end(), [](const Hub &a, const Hub &b) {
        return a.score != b.score ? a.score > b.score : (a.x != b.x ? a.x < b.x : a.y < b.y);
    });

    PointSpacing hubSpacing(120.), parcels(96.);
    PointSpacing shelterSpacing(180.);
    PointSpacing fenceSpacing(48.);
    int totalPlaced = 0;
    const int budgetMax = sv.region == Region::fjord ? 1650 : 1250;

    // PASS 1: Villages & Hamlets clustered around road junctions and fjord deltas.
    for (const auto &hub : hubs) {
        if (totalPlaced >= budgetMax * 50 / 100) {
            break;
        }
        bool major = hub.score >= 15.0;
        double minHubDist = major ? 170. : 115.;
        if (hubSpacing.near(hub.x, hub.y, minHubDist)) {
            continue;
        }
        hubSpacing.add(hub.x, hub.y);
        double radius = major ? 235. : 147.;
        int cx = int(std::floor((hub.x + 20480.) / 256.));
        int cy = int(std::floor((hub.y + 20480.) / 256.));
        std::vector<uint32_t> local;
        for (int oy = -1; oy <= 1; ++oy) {
            for (int ox = -1; ox <= 1; ++ox) {
                auto it = segGrid.find(cellKey256(cx + ox, cy + oy));
                if (it == segGrid.end()) {
                    continue;
                }
                for (uint32_t si : it->second) {
                    const auto &s = segs[si];
                    if (s.kind < 1) {
                        continue;
                    }
                    double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);
                    if ((mx - hub.x) * (mx - hub.x) + (my - hub.y) * (my - hub.y) <=
                        radius * radius) {
                        local.push_back(si);
                    }
                }
            }
        }
        totalPlaced += growNeighbourhood(sv, segs, local, hub.x, hub.y, radius, parcels);
        bool shelterPlaced = false;
        for (uint32_t si : local) {
            if (!propsOut || shelterPlaced) {
                break;
            }
            const auto &s = segs[si];
            if (s.length < 4.5) {
                continue;
            }
            double tx = (s.bx - s.ax) / s.length, ty = (s.by - s.ay) / s.length;
            double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);

            // Place a traditional Norwegian roadside bus shelter near the paved junction.
            if (!shelterPlaced && propsOut && s.kind >= 4 && !shelterSpacing.near(mx, my, 240.)) {
                for (double side : {-1., 1.}) {
                    double nx = -ty * side, ny = tx * side;
                    double sx = mx + nx * (s.radius + 2.4);
                    double sy = my + ny * (s.radius + 2.4);
                    if (!sv.inOldenSurveyCore(sx, sy) && !sv.isWetPoint(sx, sy, 5.0) &&
                        sv.slopeMag(sx, sy, 8.) < 0.22 &&
                        sv.lanes->clearance(reg, sx + 20480., sy + 20480.) >= 1.3 &&
                        (!sv.veg || sv.veg->pointTreeFree(sx, sy, 3.0))) {
                        double z = sv.exactGround(sx, sy);
                        if (z > 0.9) {
                            double ang = std::atan2(ty * side, tx * side);
                            uint32_t ax = snorm(std::cos(ang)) | (snorm(std::sin(ang)) << 16);
                            propsOut->push_back(
                                {sv.centre + V3{sx, sy, z}, ax, 2u, 0.f, 1850.f * 1850.f});
                            shelterSpacing.add(sx, sy);
                            shelterPlaced = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    // PASS 2: Waterfront Naust Boathouse Rows + Wooden Fjord Jetties!
    PointSpacing boatSpacing(75.);
    int boatsPlaced = 0;
    const int boatCap = 220;
    for (uint32_t i = 0; i < segs.size() && boatsPlaced < boatCap; i += 2) {
        const auto &s = segs[i];
        if (s.kind < 1 || s.length < 4.) {
            continue;
        }
        double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);
        if (sv.inOldenSurveyCore(mx, my) || boatSpacing.near(mx, my, 80.)) {
            continue;
        }
        double zRoad = sv.elev(mx, my);
        if (zRoad < 0.9 || zRoad > 15.0) {
            continue;
        }
        double tx = (s.bx - s.ax) / s.length, ty = (s.by - s.ay) / s.length;

        // March perpendicular to road to locate a gentle fjord or lake shoreline,
        // then compute the true shortest shoreline normal directly into open water.
        for (double side : {-1., 1.}) {
            double rnx = -ty * side, rny = tx * side;
            double shoreDist = -1.;
            double waterZ = 0.;
            for (double d = 10.; d <= 92.; d += 4.) {
                double wx = mx + rnx * d, wy = my + rny * d;
                double wz = sv.elev(wx, wy);
                int gx = int(std::floor((wx + 20480.) / gridStep));
                int gy = int(std::floor((wy + 20480.) / gridStep));
                if (wz <= 0.15 || sv.isWaterVertex(gx, gy)) {
                    shoreDist = d;
                    waterZ = std::max(0., wz);
                    break;
                }
            }
            if (shoreDist < 12.) {
                continue;
            }
            double bankDist = shoreDist - 8.0;
            if (bankDist < s.radius + 6.5) {
                continue;
            }
            double bx = mx + rnx * bankDist, by = my + rny * bankDist;
            if (sv.elev(bx, by) < 0.7 || sv.elev(bx, by) > 4.2 || sv.slopeMag(bx, by, 10.) > 0.22) {
                continue;
            }

            // Compute the true outward shoreline normal from the smooth terrain gradient
            // (always perpendicular to coastal contours), verified to reach open water.
            V3 shGrad = sv.field.gradient(sv.centre.x + bx, sv.centre.y + by, 18.);
            double gLen = std::hypot(shGrad.x, shGrad.y);
            if (gLen < 0.012) {
                continue;
            }
            double nx = -shGrad.x / gLen, ny = -shGrad.y / gLen;
            double bestWaterDist = 999.;
            for (double d = 4.; d <= 36.; d += 2.) {
                double wx = bx + nx * d, wy = by + ny * d;
                double wz = sv.elev(wx, wy);
                int gx = int(std::lround((wx + 20480.) / gridStep));
                int gy = int(std::lround((wy + 20480.) / gridStep));
                if (wz <= waterZ + 0.06 || sv.isWaterVertex(gx, gy)) {
                    bestWaterDist = d;
                    break;
                }
            }
            if (bestWaterDist > 26.) {
                continue;
            }

            Rng rng(hash2(int32_t(bx), int32_t(by), uint32_t(sv.region) + 303u));
            int rowLen = rng.randint(2, 5);
            // Point +u directly toward the water so boathouse double doors face the fjord/lake!
            double boatAngle = std::atan2(ny, nx);
            double alongX = -ny, alongY = nx;
            int placedRow = 0;
            double jettyBaseX = 0., jettyBaseY = 0.;
            bool haveJettySpot = false;

            for (int k = 0; k < rowLen && boatsPlaced < boatCap; ++k) {
                double offset = (k - 0.5 * (rowLen - 1)) * rng.range(6.8, 8.2);
                double px = bx + alongX * offset;
                double py = by + alongY * offset;
                // Adjust slightly forward/back to hug the 1.0..2.6 m shoreline contour.
                for (double tweak : {0., -3., 3., -6., 6.}) {
                    double qx = px + nx * tweak, qy = py + ny * tweak;
                    double qz = sv.elev(qx, qy);
                    if (qz < 0.75 || qz > 3.6) {
                        continue;
                    }
                    double bL = rng.range(6.4, 9.6);
                    double bW = rng.range(3.9, 5.2);
                    double bE = rng.range(1.8, 2.5);
                    double bR = bW * rng.range(0.26, 0.36);
                    if (sv.tryPlace(qx, qy, boatAngle + rng.range(-.04, .04), bL, bW, bE, bR,
                                    Use::boat, uint8_t(rng.next() & 255u), 2.1, 2.6)) {
                        ++placedRow;
                        ++boatsPlaced;
                        ++totalPlaced;
                        if (!haveJettySpot || k == rowLen / 2) {
                            jettyBaseX = qx + nx * (0.5 * bL + 0.5);
                            jettyBaseY = qy + ny * (0.5 * bL + 0.5);
                            haveJettySpot = true;
                        }
                        break;
                    }
                }
            }
            if (placedRow > 0) {
                boatSpacing.add(mx, my);
                // March forward from the boathouse front door to the exact waterline (z <= waterZ + 0.08)
                // so the wooden jetty starts right at the bank edge and extends cleanly out over open water!
                if (propsOut && haveJettySpot) {
                    double wlDist = -1.;
                    for (double d = 0.; d <= 26.; d += 0.5) {
                        double wx = jettyBaseX + nx * d, wy = jettyBaseY + ny * d;
                        if (sv.elev(wx, wy) <= waterZ + 0.08) {
                            wlDist = d;
                            break;
                        }
                    }
                    if (wlDist >= 0.) {
                        double jx = jettyBaseX + nx * std::max(0., wlDist - 0.5);
                        double jy = jettyBaseY + ny * std::max(0., wlDist - 0.5);
                        double midZ = sv.elev(jx + nx * 3.5, jy + ny * 3.5);
                        double tipZ = sv.elev(jx + nx * 7.0, jy + ny * 7.0);
                        bool openWater = waterZ <= 0.1 ? (midZ <= -0.05 && tipZ <= -0.20)
                                                       : (midZ <= waterZ + 0.02 && tipZ <= waterZ + 0.02);
                        if (openWater) {
                            double jz = waterZ + 0.54;
                            uint32_t jAxis = snorm(nx) | (snorm(ny) << 16);
                            propsOut->push_back({sv.centre + V3{jx, jy, jz}, jAxis, 4u, 0.f,
                                                 2200.f * 2200.f});
                        }
                    }
                }
                break;
            }
        }
    }

    // PASS 3: Road & Historic Fjord-Trail Dead-End Destinations!
    // Every rural spur, mountain track, and fjord footpath (e.g. Skageflå/Knivsflå) leads to a destination.
    PointSpacing deadEndSpacing(48.);
    int deadEndCap = budgetMax * 28 / 100;
    int deadEndPlaced = 0;
    for (uint32_t ni : deadEnds) {
        if (deadEndPlaced >= deadEndCap || totalPlaced >= budgetMax) {
            break;
        }
        const auto &n = nodes[ni];
        double x = n.sumX / n.deg, y = n.sumY / n.deg;
        if (deadEndSpacing.near(x, y, n.maxKind == 0 ? 110. : 48.)) {
            continue;
        }
        double z = sv.elev(x, y);
        if (z < 1.2 || z > 1000.) {
            continue;
        }
        const bool trailOnly = n.roadDeg == 0;
        const auto &s = segs[trailOnly ? n.firstSeg : n.firstRoadSeg];
        double rawTx = trailOnly ? n.sumTx : n.roadTx;
        double rawTy = trailOnly ? n.sumTy : n.roadTy;
        double dirLen = std::hypot(rawTx, rawTy);
        if (dirLen < 1e-4) {
            continue;
        }
        // Outward direction past the road/trail terminus.
        double ox = -rawTx / dirLen, oy = -rawTy / dirLen;
        double px = -oy, py = ox;
        Rng rng(hash2(int32_t(x), int32_t(y), uint32_t(sv.region) + 509u));

        if (trailOnly) {
            // Historic footpath terminus: either fjord boat landing (low elev) or ledge farm/seter!
            if (z < 18.) {
                // Search toward water for a shoreline naust boathouse + jetty!
                double bestDx = 0., bestDy = 0., bestD = 999.;
                for (int d = 0; d < 8; ++d) {
                    double a = d * (pi * .25);
                    for (double r = 8.; r <= 48.; r += 4.) {
                        if (sv.elev(x + std::cos(a) * r, y + std::sin(a) * r) <= 0.15) {
                            if (r < bestD) {
                                bestD = r;
                                bestDx = std::cos(a);
                                bestDy = std::sin(a);
                            }
                            break;
                        }
                    }
                }
                if (bestD < 48.) {
                    double bx = x + bestDx * std::max(0., bestD - 7.);
                    double by = y + bestDy * std::max(0., bestD - 7.);
                    double ang = std::atan2(bestDy, bestDx);
                    if (sv.tryPlace(bx, by, ang, rng.range(6.4, 8.8), rng.range(4.0, 5.0), 2.1,
                                    1.4, Use::boat, uint8_t(rng.next() & 255u), 2.2, 2.2)) {
                        deadEndSpacing.add(x, y);
                        ++deadEndPlaced;
                        ++totalPlaced;
                        if (propsOut) {
                            double wlDist = -1.;
                            for (double d = 4.; d <= 26.; d += 0.5) {
                                if (sv.elev(bx + bestDx * d, by + bestDy * d) <= 0.08) {
                                    wlDist = d;
                                    break;
                                }
                            }
                            if (wlDist >= 4.) {
                                double jx = bx + bestDx * (wlDist - 0.5);
                                double jy = by + bestDy * (wlDist - 0.5);
                                if (sv.elev(jx + bestDx * 3.5, jy + bestDy * 3.5) <= -0.05 &&
                                    sv.elev(jx + bestDx * 7.0, jy + bestDy * 7.0) <= -0.20) {
                                    uint32_t jAxis = snorm(bestDx) | (snorm(bestDy) << 16);
                                    propsOut->push_back({sv.centre + V3{jx, jy, 0.54}, jAxis, 4u,
                                                         0.f, 2200.f * 2200.f});
                                }
                            }
                        }
                    }
                }
            } else if (z >= 55.) {
                // Historic fjord-ledge farmstead or mountain seter cabin (Skageflå / Knivsflå style).
                int got = 0;
                double ang = std::atan2(py, px);
                for (int c = 0; c < 2; ++c) {
                    double cx = x + ox * (7. + c * 11.) + px * (c ? 8. : 0.);
                    double cy = y + oy * (7. + c * 11.) + py * (c ? 8. : 0.);
                    Use use = c == 0 ? Use::cabin : Use::store;
                    if (sv.tryPlace(cx, cy, ang + rng.range(-.2, .2),
                                    use == Use::cabin ? rng.range(7.0, 10.2) : rng.range(5.0, 7.2),
                                    use == Use::cabin ? rng.range(5.0, 6.8) : rng.range(4.0, 5.2),
                                    rng.range(2.2, 3.0), rng.range(1.4, 2.2), use,
                                    uint8_t(rng.next() & 255u), 4.0, 2.2)) {
                        ++got;
                    }
                }
                if (got > 0) {
                    deadEndSpacing.add(x, y);
                    deadEndPlaced += got;
                    totalPlaced += got;
                }
            }
            continue;
        }

        if (z < 270.) {
            // Valley / driveway dead-end: full farmstead or residence right at the driveway end!
            int got = 0;
            for (double side : {1., -1.}) {
                got = placeFarmstead(sv, x + ox * 4., y + oy * 4., ox, oy, side, s.radius, rng,
                                     propsOut, &fenceSpacing);
                if (got > 0) {
                    break;
                }
            }
            if (!got) {
                // Try placing a house or hillside cottage directly ahead or beside the cul-de-sac.
                double ang = std::atan2(py, px);
                bool croft = rng.uniform() < .46;
                double length = croft ? rng.range(6.,9.) : rng.range(9.,13.);
                double width = croft ? rng.range(4.5,6.3) : rng.range(6.6,8.8);
                double eave = croft ? rng.range(2.3,3.) : rng.range(3.,4.3);
                double rise = width * rng.range(.26,.39);
                uint8_t variant = uint8_t(rng.next());
                for (double dist : {9.5, 14.5, 20.}) {
                    for (double lat : {0., 9., -9.}) {
                        double cx = x + ox * dist + px * lat;
                        double cy = y + oy * dist + py * lat;
                        if (sv.tryPlace(cx, cy, ang, length, width, eave, rise,
                                        croft ? Use::cabin : Use::home, variant, 4.5, 2.6)) {
                            got = 1;
                            break;
                        }
                    }
                    if (got) {
                        break;
                    }
                }
            }
            if (got > 0) {
                deadEndSpacing.add(x, y);
                deadEndPlaced += got;
                totalPlaced += got;
            }
        } else {
            // High mountain / alpine track dead-end: cozy Norwegian seter / hytte outpost!
            int cabins = rng.randint(1, 3);
            int got = 0;
            double ang = std::atan2(py, px);
            for (int c = 0; c < cabins; ++c) {
                double along = rng.range(7., 18.) + c * 9.;
                double lat = (c == 0 ? 0. : (c == 1 ? 10. : -10.)) + rng.range(-3., 3.);
                double cx = x + ox * along + px * lat;
                double cy = y + oy * along + py * lat;
                Use use = c == 2 ? Use::store : Use::cabin;
                double l = use == Use::store ? rng.range(4.8, 7.0) : rng.range(6.4, 9.8);
                double w = use == Use::store ? rng.range(3.8, 5.2) : rng.range(4.6, 6.8);
                double eave = rng.range(2.0, 2.9);
                double rise = w * rng.range(0.24, 0.34);
                double yaw = ang + rng.range(-.25, .25);
                if (sv.tryPlace(cx, cy, yaw, l, w, eave, rise, use,
                                uint8_t(rng.next() & 255u), 4.5, 2.6)) {
                    ++got;
                }
            }
            if (got > 0) {
                deadEndSpacing.add(x, y);
                deadEndPlaced += got;
                totalPlaced += got;
            }
        }
    }

    // PASS 4: Organic Roadside Valley Farmsteads (Gårdsbruk) along open meadows!
    auto &farmSpacing = parcels;
    for (uint32_t i = 0; i < segs.size() && totalPlaced < budgetMax; ++i) {
        const auto &s = segs[i];
        if (s.kind < 2 || s.length < 5.0) {
            continue;
        }
        double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);
        if (sv.inOldenSurveyCore(mx, my)) {
            continue;
        }
        double z = sv.elev(mx, my);
        if (z < 1.5 || z > 250.) {
            continue;
        }
        Rng rng(hash2(int32_t(mx), int32_t(my), uint32_t(sv.region) + 733u));
        double spacing = rng.range(115., 185.);
        if (farmSpacing.near(mx, my, spacing)) {
            continue;
        }
        double tx = (s.bx - s.ax) / s.length, ty = (s.by - s.ay) / s.length;
        // Evaluate both sides and choose the flatter, clearer meadow side.
        double bestSide = 0., bestScore = -1e9;
        for (double side : {-1., 1.}) {
            double nx = -ty * side, ny = tx * side;
            double sx = mx + nx * (s.radius + 16.), sy = my + ny * (s.radius + 16.);
            if (sv.isWetPoint(sx, sy, 12.) || sv.elev(sx, sy) < 1.2) {
                continue;
            }
            if (sv.veg && !sv.veg->pointTreeFree(sx, sy, 10.)) {
                continue;
            }
            double sl = sv.slopeMag(sx, sy, 12.);
            if (sl > 0.24) {
                continue;
            }
            double sc = (0.26 - sl) * 10. + (sv.veg ? double(sv.veg->reflAt(sx, sy)) * 0.25 : 0.);
            if (sc > bestScore) {
                bestScore = sc;
                bestSide = side;
            }
        }
        if (bestSide != 0.) {
            int got = placeFarmstead(sv, mx, my, tx, ty, bestSide, s.radius, rng, propsOut,
                                     &fenceSpacing);
            if (got > 0) {
                farmSpacing.add(mx, my);
                totalPlaced += got;
            }
        }
    }

    // PASS 5: Roadside Civil Infrastructure Props (Utility Poles, Snow Poles, Granite Guard Stones,
    // Pasture Fences) — only built when rendering props (Villages::create).
    if (!propsOut) {
        return;
    }
    PointSpacing poleSpacing(48.);
    PointSpacing snowSpacing(26.);
    PointSpacing stoneSpacing(5.2);

    const size_t poleCap = 1400, snowCap = 1800, stoneCap = 750, fenceCap = 900;
    size_t poles = 0, snows = 0, stones = 0, fences = 0;

    for (const auto &s : segs) {
        if (s.kind < 3 || s.length < 3.5) {
            continue;
        }
        double tx = (s.bx - s.ax) / s.length, ty = (s.by - s.ay) / s.length;
        double lx = -ty, ly = tx; // consistent left normal

        // Utility / power poles along paved roads (kind 3..5, valley & lower slopes).
        if (poles < poleCap) {
            double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);
            if (!sv.inOldenSurveyCore(mx, my) && !poleSpacing.near(mx, my, 54.)) {
                double zRoad = sv.elev(mx, my);
                if (zRoad >= 1.2 && zRoad <= 340.) {
                    double px = mx + lx * (s.radius + 2.3);
                    double py = my + ly * (s.radius + 2.3);
                    if (!sv.isWetPoint(px, py, 3.5) && sv.slopeMag(px, py, 8.) < 0.42 &&
                        sv.lanes->clearance(reg, px + 20480., py + 20480.) >= 1.6 &&
                        !sv.occupied.overlaps({px, py, tx, ty, 0.8, 0.8, false}, 2.0)) {
                        double z = sv.exactGround(px, py);
                        if (z >= 0.8) {
                            uint32_t axis = snorm(tx) | (snorm(ty) << 16);
                            propsOut->push_back(
                                {sv.centre + V3{px, py, z}, axis, 0u, 0.f, 2000.f * 2000.f});
                            poleSpacing.add(px, py);
                            ++poles;
                        }
                    }
                }
            }
        }

        // Iconic Norwegian orange snow poles (brøytestikker) along major asphalt roads (kind 4..5).
        if (s.kind >= 4 && snows < snowCap) {
            int steps = std::max(1, int(std::floor(s.length / 28.)));
            for (int st = 0; st < steps && snows < snowCap; ++st) {
                double frac = (st + 0.5) / steps;
                double rx = s.ax + (s.bx - s.ax) * frac;
                double ry = s.ay + (s.by - s.ay) * frac;
                if (sv.inOldenSurveyCore(rx, ry) || snowSpacing.near(rx, ry, 28.)) {
                    continue;
                }
                double zRoad = sv.elev(rx, ry);
                if (zRoad < 1.2 || zRoad > 1050.) {
                    continue;
                }
                // Place snow pole on outer/downhill verge (or alternating sides on flat valleys).
                double zL = sv.elev(rx + lx * 5., ry + ly * 5.);
                double zR = sv.elev(rx - lx * 5., ry - ly * 5.);
                double side = (zL < zR - 0.35) ? 1. : (zR < zL - 0.35) ? -1.
                              : ((hash2(int32_t(rx), int32_t(ry), 17u) & 1u) ? 1. : -1.);
                double px = rx + lx * side * (s.radius + 0.55);
                double py = ry + ly * side * (s.radius + 0.55);
                if (sv.isWetPoint(px, py, 1.5)) {
                    continue;
                }
                double z = sv.exactGround(px, py);
                if (z >= 0.6 && std::abs(z - zRoad) < 1.8 &&
                    sv.lanes->clearance(reg, px + 20480., py + 20480.) >= 0.20) {
                    uint32_t axis = snorm(tx) | (snorm(ty) << 16);
                    propsOut->push_back(
                        {sv.centre + V3{px, py, z}, axis, 1u, 0.f, 760.f * 760.f});
                    snowSpacing.add(rx, ry);
                    ++snows;
                }
            }
        }

        // Classic Norwegian granite roadside guard stones (stabbesteiner) along steep fjord drops.
        if (s.kind >= 4 && stones < stoneCap) {
            double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);
            if (!sv.inOldenSurveyCore(mx, my)) {
                double zRoad = sv.elev(mx, my);
                double zL = sv.elev(mx + lx * 8., my + ly * 8.);
                double zR = sv.elev(mx - lx * 8., my - ly * 8.);
                double dropL = zRoad - zL, dropR = zRoad - zR;
                double side = dropL > dropR ? 1. : -1.;
                double drop = std::max(dropL, dropR);
                if (zRoad > 2.5 && drop > 2.0) {
                    int nBlocks = std::max(1, int(std::floor(s.length / 5.5)));
                    for (int k = 0; k < nBlocks && stones < stoneCap; ++k) {
                        double frac = (k + 0.5) / nBlocks;
                        double rx = s.ax + (s.bx - s.ax) * frac;
                        double ry = s.ay + (s.by - s.ay) * frac;
                        double px = rx + lx * side * (s.radius + 0.55);
                        double py = ry + ly * side * (s.radius + 0.55);
                        if (stoneSpacing.near(px, py, 4.8) || sv.isWetPoint(px, py, 1.5)) {
                            continue;
                        }
                        double z = sv.exactGround(px, py);
                        if (z > 1.0 && std::abs(z - sv.elev(rx, ry)) < 1.6) {
                            uint32_t axis = snorm(tx) | (snorm(ty) << 16);
                            propsOut->push_back(
                                {sv.centre + V3{px, py, z}, axis, 5u, 0.f, 920.f * 920.f});
                            stoneSpacing.add(px, py);
                            ++stones;
                        }
                    }
                }
            }
        }

        // Roadside timber pasture fences along flat cleared valley meadows.
        if (s.kind >= 3 && s.length >= 10. && fences < fenceCap) {
            double mx = .5 * (s.ax + s.bx), my = .5 * (s.ay + s.by);
            if (!sv.inOldenSurveyCore(mx, my) && !fenceSpacing.near(mx, my, 65.)) {
                double z = sv.elev(mx, my);
                if (z >= 1.5 && z <= 180. && sv.slopeMag(mx, my, 10.) < 0.16 &&
                    (!sv.veg || sv.veg->pointTreeFree(mx, my, 8.))) {
                    Rng rng(hash2(int32_t(mx), int32_t(my), 911u));
                    if (rng.uniform() < 0.35) {
                        double side = (rng.next() & 1u) ? 1. : -1.;
                        double nx = lx * side, ny = ly * side;
                        uint32_t fAxis = snorm(tx) | (snorm(ty) << 16);
                        int nSec = std::min(4, std::max(2, int(s.length / 6.0)));
                        bool any = false;
                        for (int k = 0; k < nSec && fences < fenceCap; ++k) {
                            double dAlong = (k - 0.5 * (nSec - 1)) * 6.0;
                            double fx = mx + tx * dAlong + nx * (s.radius + 3.0);
                            double fy = my + ty * dAlong + ny * (s.radius + 3.0);
                            if (sv.isWetPoint(fx, fy, 3.0) ||
                                sv.lanes->clearance(reg, fx + 20480., fy + 20480.) < 1.3 ||
                                sv.occupied.overlaps({fx, fy, tx, ty, 3.0, 0.5, false}, 1.5)) {
                                continue;
                            }
                            double z0 = sv.exactGround(fx - tx * 3.0, fy - ty * 3.0);
                            double z1 = sv.exactGround(fx + tx * 3.0, fy + ty * 3.0);
                            double zm = sv.exactGround(fx, fy);
                            if (z0 < 0.7 || z1 < 0.7 || std::abs(z1 - z0) > 1.2) {
                                continue;
                            }
                            propsOut->push_back({sv.centre + V3{fx, fy, std::min(zm, .5 * (z0 + z1))},
                                                 fAxis, 3u, float((z1 - z0) / 6.0), 820.f * 820.f});
                            ++fences;
                            any = true;
                        }
                        if (any) {
                            fenceSpacing.add(mx, my);
                        }
                    }
                }
            }
        }
    }
    if (sv.boxes) {
        auto localRoads = [&](village::Driveway &plan) {
            int x = int((plan.start.x + 20480.) / 256.);
            int y = int((plan.start.y + 20480.) / 256.);
            for (int j = y - 1; j <= y + 1; ++j) {
                for (int i = x - 1; i <= x + 1; ++i) {
                    auto it = segGrid.find(cellKey256(i, j));
                    if (it == segGrid.end()) {
                        continue;
                    }
                    for (auto id : it->second) {
                        const auto &s = segs[id];
                        plan.offer({s.ax, s.ay, 0.}, {s.bx, s.by, 0.}, false, s.kind == 0);
                    }
                }
            }
        };
        connectSites(sv, localRoads, *propsOut, firstProp, access);
        // Dress completed drives only. Work on a private occupancy map so
        // scenery cannot change the road network or the next building site.
        Occupancy details;
        PointSpacing parking(18.), lights(48.);
        for (size_t j = firstProp; j < propsOut->size(); ++j) {
            const auto &p = (*propsOut)[j];
            auto v = p.anchor - sv.centre;
            details.add({v.x, v.y, int16_t(p.axis) / 32767., int16_t(p.axis >> 16) / 32767.,
                         p.mesh == 3 ? 3. : .45, .45});
        }
        auto place = [&](double x, double y, double u, double v, uint16_t mesh, double a,
                         double b, double range) {
            PlacedBox box{x, y, u, v, a, b};
            if (sv.occupied.overlaps(box, .25) || details.overlaps(box, .28) ||
                sv.isWetPoint(x, y, a) || (sv.crowns && !sv.crowns->footprintClear(x, y, a)) ||
                sv.lanes->clearance(reg, x + 20480., y + 20480.) < std::hypot(a, b)) {
                return false;
            }
            double z = sv.exactGround(x, y);
            double front = sv.exactGround(x + u * a, y + v * a);
            double back = sv.exactGround(x - u * a, y - v * a);
            double grade = (front - back) / (2. * a);
            if (z < .8 || std::abs(grade) > .14 || std::abs(.5 * (front + back) - z) > .08 ||
                std::abs(sv.exactGround(x - v * b, y + u * b) - z) > .09 ||
                std::abs(sv.exactGround(x + v * b, y - u * b) - z) > .09) {
                return false;
            }
            details.add(box);
            propsOut->push_back({sv.centre + V3{x, y, z}, snorm(u) | (snorm(v) << 16),
                                 mesh, float(grade), float(range * range)});
            return true;
        };
        for (const auto &q : *sv.boxes) {
            if (q.region != reg || q.flag != 4) continue;
            uint32_t seed = hash2(int(q.x * 8), int(q.y * 8));
            double u = std::cos(q.angle), v = std::sin(q.angle);
            double side = (seed & 1) ? 1. : -1.;
            if (q.width >= 2. && q.length > 5. && (seed >> 10) % 5 && !parking.near(q.x, q.y, 13.)) {
                double offset = .5 * q.length - 2.6;
                double x = q.x - u * offset, y = q.y - v * offset;
                if (place(x, y, side * u, side * v, uint16_t(6 + seed % 4), 2.22, .94, 1350.))
                    parking.add(x, y);
            }
            if ((seed >> 5) % 4 == 0) {
                double r = side * (.5 * q.width + .38);
                place(q.x - v * r, q.y + u * r, u, v, 10, .31, .31, 520.);
            }
        }
        // Keep lighting on the inhabited stretches of through roads.
        for (const auto &s : segs) {
            if (s.kind < 3 || s.length < 4.) continue;
            double u = (s.bx - s.ax) / s.length, v = (s.by - s.ay) / s.length;
            double x = .5 * (s.ax + s.bx), y = .5 * (s.ay + s.by);
            if (lights.near(x, y, 42.) || !sv.occupied.overlaps({x, y, u, v, 31., 38.}, 0.))
                continue;
            double r = s.radius + 1.25;
            uint16_t type = hash2(int(x), int(y)) % 5 ? 11 : 12;
            if (place(x - v * r, y + u * r, u, v, type, .38, .38, 900.))
                lights.add(x, y);
        }

    }
}

// Generate Scottish Highlands crofting townships (Isle of Skye) or Icelandic valley farmsteads
// (Tundra). Spatially stratified per 2.5 km sector so every habitable coastal apron and valley glen
// is populated.
void generateRegionalSettlements(SiteValidator &sv, std::vector<Villages::Prop> *propsOut) {
    RegionalCover cover;
    if (!cover.load(sv.region)) {
        return;
    }
    const bool isSkye = sv.region == Region::skye;
    const double step = isSkye ? 200. : 240.;
    const double sectorSize = isSkye ? 2400. : 3000.;
    const int sectorCap = isSkye ? 2 : 2;

    struct Candidate {
        double x, y, score, coastAngle;
        int sx, sy;
        bool nearCoast{};
    };
    std::vector<Candidate> sites;
    sites.reserve(3072);

    for (double y = -18800.; y <= 18800.; y += step) {
        for (double x = -18800.; x <= 18800.; x += step) {
            Rng rng(hash2(int32_t(x), int32_t(y), uint32_t(sv.region) * 131u + 17u));
            double cx = x + rng.range(-step * .38, step * .38);
            double cy = y + rng.range(-step * .38, step * .38);
            double z = sv.elev(cx, cy);
            if (isSkye) {
                if (z < 3.5 || z > 170.0) {
                    continue;
                }
            } else {
                // Icelandic farmsteads sit on elevated vegetated benches well above glacial outwash.
                if (z < 8.0 || z > 235.0) {
                    continue;
                }
            }
            if (sv.isWetPoint(cx, cy, 16.)) {
                continue;
            }
            double sl = sv.slopeMag(cx, cy, 16.);
            if (sl > (isSkye ? 0.25 : 0.24)) {
                continue;
            }
            auto [r, g] = cover.sample(cx, cy);
            if (isSkye) {
                if (r < 128) {
                    continue; // require green Highland pasture / crofting ground
                }
            } else {
                // Tundra: r > 128 is moss/meadow, r < 128 is glacier ice. Require lush ice-free terrace!
                if (r < 138) {
                    continue;
                }
                // Check wider neighborhood to stay well clear of glacier ice tongues.
                bool clean = true;
                for (double oy : {-40., 0., 40.}) {
                    for (double ox : {-40., 0., 40.}) {
                        if (cover.sample(cx + ox, cy + oy).first < 130) {
                            clean = false;
                            break;
                        }
                    }
                    if (!clean) {
                        break;
                    }
                }
                if (!clean) {
                    continue;
                }
            }

            // Estimate contour orientation (perpendicular to gradient) and coastal attraction.
            V3 grad = sv.field.gradient(sv.centre.x + cx, sv.centre.y + cy, 24.);
            double contourAngle = std::hypot(grad.x, grad.y) > 0.015
                                      ? std::atan2(grad.x, -grad.y)
                                      : rng.range(0., 2. * pi);
            bool nearCoast = false;
            if (isSkye) {
                for (int d = 0; d < 8 && !nearCoast; ++d) {
                    double a = d * (pi * .25);
                    for (double dist : {140., 360., 700.}) {
                        if (sv.elev(cx + std::cos(a) * dist, cy + std::sin(a) * dist) <= 0.2) {
                            nearCoast = true;
                            break;
                        }
                    }
                }
            }
            double score = (0.28 - sl) * 12. + (double(r) / 255.) * 4.5 +
                           (nearCoast ? 4.2 : 0.) + (z < 75. ? 1.8 : 0.) + rng.range(0., 1.2);
            int sx = int(std::floor((cx + 20480.) / sectorSize));
            int sy = int(std::floor((cy + 20480.) / sectorSize));
            sites.push_back({cx, cy, score, contourAngle, sx, sy, nearCoast});
        }
    }

    std::sort(sites.begin(), sites.end(), [](const Candidate &a, const Candidate &b) {
        return a.score != b.score ? a.score > b.score : (a.x != b.x ? a.x < b.x : a.y < b.y);
    });

    PointSpacing spacing(isSkye ? 340. : 480.);
    std::unordered_map<uint64_t, int> sectorCounts;
    const int maxSites = isSkye ? 140 : 65;
    int clusters = 0;

    for (const auto &site : sites) {
        if (clusters >= maxSites) {
            break;
        }
        uint64_t skey = (uint64_t(uint32_t(site.sx)) << 32) | uint32_t(site.sy);
        if (sectorCounts[skey] >= sectorCap) {
            continue;
        }
        if (spacing.near(site.x, site.y, isSkye ? 380. : 520.)) {
            continue;
        }
        Rng rng(hash2(int32_t(site.x), int32_t(site.y), uint32_t(sv.region) * 997u + 31u));
        double tx = std::cos(site.coastAngle), ty = std::sin(site.coastAngle);
        double nx = -ty, ny = tx;
        int placedHere = 0;

        if (isSkye) {
            // Scottish Highlands crofting cluster: 1-3 lime-washed white cottages + 1-2 dry-stone byres.
            int dwellings = site.nearCoast ? rng.randint(2, 4) : rng.randint(1, 2);
            for (int k = 0; k < dwellings; ++k) {
                double along = (k - 0.5 * (dwellings - 1)) * rng.range(26., 42.);
                double cross = rng.range(-12., 12.);
                double hx = site.x + tx * along + nx * cross;
                double hy = site.y + ty * along + ny * cross;
                double l = rng.range(9.5, 13.8);
                double w = rng.range(6.2, 7.8);
                double eave = rng.range(2.8, 4.1);
                double rise = w * rng.range(0.30, 0.38);
                if (sv.tryPlace(hx, hy, site.coastAngle + rng.range(-.12, .12), l, w, eave, rise,
                                Use::home, uint8_t(rng.next() & 255u), 6.0, 0.)) {
                    ++placedHere;
                    // Companion stone byre tucked beside or behind the cottage.
                    double bx = hx + tx * rng.range(13., 19.) * ((k & 1) ? 1. : -1.) +
                                nx * rng.range(5., 11.);
                    double by = hy + ty * rng.range(13., 19.) * ((k & 1) ? 1. : -1.) +
                                ny * rng.range(5., 11.);
                    double bAng =
                        site.coastAngle + ((rng.next() & 1u) ? 0. : 0.5 * pi) + rng.range(-.08, .08);
                    if (sv.tryPlace(bx, by, bAng, rng.range(8.5, 13.2), rng.range(5.4, 7.2),
                                    rng.range(2.3, 3.3), rng.range(1.6, 2.5), Use::barn,
                                    uint8_t(rng.next() & 255u), 4.5, 0.)) {
                        ++placedHere;
                    }
                }
            }
        } else {
            // Icelandic valley farmstead: bright white/grey corrugated farmhouse + colored-roof barn + shed.
            double l = rng.range(10.5, 14.5);
            double w = rng.range(7.2, 9.6);
            double eave = rng.range(3.2, 4.5);
            double rise = w * rng.range(0.28, 0.36);
            uint8_t houseVar = uint8_t(rng.next() & 255u);
            if (sv.tryPlace(site.x, site.y, site.coastAngle, l, w, eave, rise, Use::home, houseVar,
                            6.0, 0.)) {
                ++placedHere;
                double bx = site.x + tx * rng.range(18., 25.) + nx * rng.range(4., 12.);
                double by = site.y + ty * rng.range(18., 25.) + ny * rng.range(4., 12.);
                if (sv.tryPlace(bx, by, site.coastAngle + (rng.next() & 1u ? 0. : 0.5 * pi),
                                rng.range(13.0, 19.5), rng.range(8.0, 10.4), rng.range(3.6, 4.9),
                                rng.range(2.4, 3.6), Use::barn, uint8_t(rng.next() & 255u), 5.0,
                                0.)) {
                    ++placedHere;
                }
                if (rng.uniform() < 0.7) {
                    double sx = site.x - tx * rng.range(12., 18.) + nx * rng.range(-8., 8.);
                    double sy = site.y - ty * rng.range(12., 18.) + ny * rng.range(-8., 8.);
                    if (sv.tryPlace(sx, sy, site.coastAngle, rng.range(5.5, 8.5),
                                    rng.range(4.4, 6.2), rng.range(2.2, 3.0), rng.range(1.2, 2.0),
                                    Use::store, uint8_t(rng.next() & 255u), 4.5, 0.)) {
                        ++placedHere;
                    }
                }
            }
        }

        if (placedHere > 0) {
            spacing.add(site.x, site.y);
            ++sectorCounts[skey];
            ++clusters;
            // Add a short perimeter pasture fence run around the croft/farmstead.
            if (propsOut) {
                uint32_t fAxis = snorm(tx) | (snorm(ty) << 16);
                for (int s = -2; s <= 2; ++s) {
                    double fx = site.x + tx * (s * 6.0) - nx * 13.0;
                    double fy = site.y + ty * (s * 6.0) - ny * 13.0;
                    if (sv.isWetPoint(fx, fy, 4.) ||
                        sv.occupied.overlaps({fx, fy, tx, ty, 3.0, 0.5, false}, 2.0)) {
                        continue;
                    }
                    double z0 = sv.exactGround(fx - tx * 3.0, fy - ty * 3.0);
                    double z1 = sv.exactGround(fx + tx * 3.0, fy + ty * 3.0);
                    double zm = sv.exactGround(fx, fy);
                    if (z0 < 1.0 || z1 < 1.0 || std::abs(z1 - z0) > 1.3) {
                        continue;
                    }
                    propsOut->push_back({sv.centre + V3{fx, fy, std::min(zm, .5 * (z0 + z1))},
                                         fAxis, 3u, float((z1 - z0) / 6.0), 820.f * 820.f});
                }
            }
        }
    }
}

void readSurveyed(const Terrain &field, unsigned i, unsigned j,
                  std::vector<Villages::Building> &dest, std::vector<village::Enclosure> *boxes,
                  const ContactLakes *lakes, std::vector<village::TreadCurve> &stairs,
                  Occupancy &occupied) {
    Region id = field.regions.at(i, j);
    if (unsigned(id) >= filenames.size()) {
        return;
    }
    std::string path = "assets/" + std::string(filenames[unsigned(id)]);
    path.replace(path.size() - 3, 3, "efb");
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (id == Region::olden) {
            throw std::runtime_error("Missing " + path);
        }
        return;
    }
    village::Header h{};
    if (!in.read(reinterpret_cast<char *>(&h), sizeof h) || h.magic != village::Header{}.magic ||
        h.region != unsigned(id) || h.reserved || h.count > 65536) {
        throw std::runtime_error("Bad building data " + path);
    }
    Point centre = field.origin + V3{(i + .5) * regionWidth, (j + .5) * regionWidth, 0};
    dest.reserve(dest.size() + h.count);
    for (uint32_t k = 0; k < h.count; ++k) {
        Roof r{};
        if (!in.read(reinterpret_cast<char *>(&r), sizeof r) || !r.valid()) {
            throw std::runtime_error("Invalid roof " + path);
        }
        double a = r.turn * (pi / 32768.);
        occupied.add({r.east / 64., r.north / 64., std::cos(a), std::sin(a), r.length * .125,
                      r.width * .125, r.use == Use::boat});
        dest.push_back(placeRoof(field, centre, r, lakes, stairs, styleFor(id)));
        if (boxes) {
            village::enclose(*boxes, r, int(id));
        }
    }
    if (in.peek() != std::char_traits<char>::eof()) {
        throw std::runtime_error("Unexpected building data " + path);
    }
}

void buildRoofClusters(std::vector<Villages::Building> &roofs,
                       std::vector<Villages::RoofCluster> &clusters, size_t fixedPrefix) {
    clusters.clear();
    if (roofs.empty()) {
        return;
    }
    // Sort procedural roofs spatially into 512 m bins while preserving surveyed prefix order.
    if (fixedPrefix < roofs.size()) {
        auto keyOf = [](const Villages::Building &b) {
            int cx = int(std::floor(b.anchor.x / 512.));
            int cy = int(std::floor(b.anchor.y / 512.));
            return (uint64_t(uint32_t(cy + 16384)) << 32) | uint32_t(cx + 16384);
        };
        std::stable_sort(roofs.begin() + std::ptrdiff_t(fixedPrefix), roofs.end(),
                         [&](const auto &a, const auto &b) { return keyOf(a) < keyOf(b); });
    }
    auto emitSpan = [&](size_t start, size_t end) {
        for (size_t i = start; i < end;) {
            size_t count = std::min<size_t>(32, end - i);
            V3 sum{};
            for (size_t k = 0; k < count; ++k) {
                sum += roofs[i + k].anchor - Point{};
            }
            Point c = Point{} + sum * (1. / double(count));
            double rad = 0.;
            for (size_t k = 0; k < count; ++k) {
                rad = std::max(rad, length(roofs[i + k].anchor - c) + roofs[i + k].radius());
            }
            clusters.push_back({c, float(rad + 1.), uint32_t(i), uint32_t(count)});
            i += count;
        }
    };
    if (fixedPrefix > 0) {
        emitSpan(0, std::min(fixedPrefix, roofs.size()));
    }
    if (fixedPrefix < roofs.size()) {
        emitSpan(fixedPrefix, roofs.size());
    }
}

void buildPropClusters(std::vector<Villages::Prop> &props,
                       std::vector<Villages::PropCluster> &clusters) {
    clusters.clear();
    if (props.empty()) {
        return;
    }
    // Group by mesh type first (so packVisible writes contiguous per-mesh batches with zero sort),
    // then spatially by 256 m cells for tight frustum + distance culling.
    auto keyOf = [](const Villages::Prop &p) {
        int cx = int(std::floor(p.anchor.x / 256.));
        int cy = int(std::floor(p.anchor.y / 256.));
        return std::tuple<uint16_t, int, int>{p.mesh, cy, cx};
    };
    std::sort(props.begin(), props.end(),
              [&](const auto &a, const auto &b) { return keyOf(a) < keyOf(b); });

    size_t i = 0;
    while (i < props.size()) {
        uint16_t mesh = props[i].mesh;
        int cx = int(std::floor(props[i].anchor.x / 256.));
        int cy = int(std::floor(props[i].anchor.y / 256.));
        size_t j = i + 1;
        while (j < props.size() && props[j].mesh == mesh &&
               int(std::floor(props[j].anchor.x / 256.)) == cx &&
               int(std::floor(props[j].anchor.y / 256.)) == cy && (j - i) < 64) {
            ++j;
        }
        V3 sum{};
        float maxD2 = 0.f;
        for (size_t k = i; k < j; ++k) {
            sum += props[k].anchor - Point{};
            maxD2 = std::max(maxD2, props[k].maxDist2);
        }
        Point centre = Point{} + sum * (1. / double(j - i));
        double rad = 0.;
        for (size_t k = i; k < j; ++k) {
            rad = std::max(rad, length(props[k].anchor - centre) + 12.);
        }
        clusters.push_back({centre, float(rad), maxD2, uint32_t(i), uint32_t(j - i)});
        i = j;
    }
}

void populate(const Terrain &field, std::vector<Villages::Building> &roofs,
              std::vector<Villages::RoofCluster> &roofClusters,
              std::vector<village::Enclosure> *boxes, const ContactLakes *lakes,
              std::vector<village::TreadCurve> &stairs, std::vector<Villages::Prop> *propsOut,
              std::vector<Villages::PropCluster> *propClustersOut, Villages::Access &access,
              std::vector<village::Meadow> *fields = nullptr, Survey *land = nullptr) {
    access = {};
    roofs.clear();
    roofClusters.clear();
    stairs.clear();
    if (propsOut) {
        propsOut->clear();
    }
    if (propClustersOut) {
        propClustersOut->clear();
    }
    if (!field.surveyPath.empty()) {
        return;
    }

    // Load road network once if any Norwegian region is present in the atlas.
    bool needLanes = false;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            Region id = field.regions.at(x, y);
            if (id == Region::fjord || id == Region::olden) {
                needLanes = true;
            }
        }
    }
    LaneData lanes;
    bool hasLanes = needLanes && lanes.load();

    // Load surveyed buildings first so they keep index 0..N-1 deterministically.
    std::vector<Occupancy> tileOcc(size_t((field.height / gridSide) * (field.width / gridSide)));
    int cols = field.width / gridSide;
    uint32_t loaded = 0;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < cols; ++x) {
            Region id = field.regions.at(x, y);
            if (unsigned(id) >= filenames.size()) {
                continue;
            }
            auto bit = 1u << unsigned(id);
            auto &occ = tileOcc[size_t(y * cols + x)];
            readSurveyed(field, unsigned(x), unsigned(y), roofs, (loaded & bit) ? nullptr : boxes,
                         lakes, stairs, occ);
            // Seed surveyed farm bale enclosures into occupancy too.
            for (const auto &q : plots::enclosures()) {
                if (q.region == int(id)) {
                    occ.add({q.x, q.y, std::cos(q.angle), std::sin(q.angle), q.length * .5,
                             q.width * .5, false});
                }
            }
            loaded |= bit;
        }
    }
    size_t surveyedPrefix = roofs.size();

    // Generate procedural civilization for every inhabited region tile.
    uint32_t enclosedProcedural = 0;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < cols; ++x) {
            Region id = field.regions.at(x, y);
            if (id != Region::fjord && id != Region::olden && id != Region::skye &&
                id != Region::tundra) {
                continue;
            }
            auto bit = 1u << unsigned(id);
            bool recordBoxes = boxes && !(enclosedProcedural & bit);
            Point centre = field.origin + V3{(x + .5) * regionWidth, (y + .5) * regionWidth, 0.};

            VegGrid veg;
            bool hasVeg = (id == Region::fjord || id == Region::olden) && veg.load(id);
            SurveyedCrowns crowns;
            bool hasCrowns = id == Region::olden && crowns.load();

            SiteValidator sv{field,
                             lakes,
                             hasLanes ? &lanes : nullptr,
                             hasVeg ? &veg : nullptr,
                             hasCrowns ? &crowns : nullptr,
                             id,
                             unsigned(x),
                             unsigned(y),
                             centre,
                             styleFor(id),
                             std::move(tileOcc[size_t(y * cols + x)]),
                             roofs,
                             recordBoxes ? boxes : nullptr,
                             stairs};

            if (id == Region::fjord || id == Region::olden) {
                generateNorwegianRegion(sv, propsOut, access);
                if (fields && sv.boxes && sv.lanes) {
                    size_t first = fields->size();
                    growFields(sv, *fields);
                    if (land) {
                        plantFields(sv, std::span{*fields}.subspan(first), *land);
                    }
                }
            } else {
                generateRegionalSettlements(sv, propsOut);
            }
            enclosedProcedural |= bit;
        }
    }

    if (boxes) {
        for (auto &q : plots::enclosures()) {
            if (unsigned(q.region) < filenames.size() && (loaded & (1u << q.region))) {
                boxes->push_back(q);
            }
        }
    }
    buildRoofClusters(roofs, roofClusters, surveyedPrefix);
    if (propsOut && propClustersOut) {
        buildPropClusters(*propsOut, *propClustersOut);
    }
}
} // namespace

void Villages::place(const Terrain &field, const ContactLakes *lakes) {
    props.clear();
    propClusters.clear();
    populate(field, roofs, roofClusters, nullptr, lakes, stairs, nullptr, nullptr, access);
    farNoShadow.reserve(roofs.size());
}

uint32_t Villages::packVisible(const Camera &camera, VkExtent2D size, void *destination,
                               double density, double clearanceSquared) {
    const auto lens = camera.lens(double(size.width) / size.height);
    const double tx = lens.right.w * (1. + std::abs(lens.offset.x));
    const double ty = lens.up.w * (1. + std::abs(lens.offset.y));
    const double sx = std::sqrt(1. + tx * tx), sy = std::sqrt(1. + ty * ty);
    const double metresPerPixel = 2. * lens.up.w / size.height;
    const auto capacity = uint32_t(roofs.size());
    auto cursor = static_cast<char *>(destination);
    uint32_t shadowCoarse = 0, fine = capacity;
    farNoShadow.clear();

    // Match villages_shadow.vert/frag smooth distance fade [1.25, 2.0] m/px and
    // adaptive shadow reach [72 -> 22] m so CPU shadow culling is 100% pop-free.
    constexpr double shadowCutoff = 2.05;
    constexpr double deckShadowCutoff = 3.55;
    auto maxShadowPad = [](double mpp) {
        double t = std::clamp((mpp - .35) / (1.85 - .35), 0., 1.);
        t = t * t * (3. - 2. * t);
        return 72. + (22. - 72.) * t + 4.;
    };

    auto packBuilding = [&](uint32_t idx) {
        const Building &item = roofs[idx];
        V3 d = item.anchor - camera.eye;
        double horizontal = d.x * d.x + d.y * d.y;
        if (horizontal > 64000. * 64000.) {
            return;
        }
        // First term of the camera tangent-frame drop. Error <.082 m out to
        // 64 km and covered by the sphere margin. Vertices use full dropAt().
        d.z -= horizontal * (.5 / 6371000.);
        double f = dot(d, camera.axes.forward);
        double baseMpp = std::max(0., f - item.radius()) * metresPerPixel;
        bool castShadow = shadows && baseMpp <= shadowCutoff;
        double envelope = item.radius() + (castShadow ? maxShadowPad(baseMpp) : 0.);
        if (f + envelope < camera.nearPlane ||
            std::abs(dot(d, camera.axes.right)) > f * tx + envelope * sx ||
            std::abs(dot(d, camera.axes.up)) > f * ty + envelope * sy) {
            return;
        }
        bool close = (f - item.radius()) * metresPerPixel < .22;
        if (!close && !castShadow) {
            farNoShadow.push_back(idx);
            return;
        }
        auto at = close ? --fine : shadowCoarse++;
        uint32_t support = item.support;
        if (close && item.profile()) {
            // Evaluate the terrain morph at the foot of the stairs using
            // the same horizontal distance and altitude floor as terrain.vert.
            double toe = double((item.dimension >> 8) & 255) * .125 + 2.442;
            double x = d.x + toe * (int16_t(item.axis >> 16) / 32767.);
            double y = d.y - toe * (int16_t(item.axis) / 32767.);
            double ratio =
                std::sqrt(std::max(clearanceSquared, x * x + y * y)) / (gridStep * .25 * density);
            support = village::Footing::blend(support, stairs[item.profile() - 1], ratio);
        }
        Instance value{pack(item.anchor - camera.eye, std::bit_cast<float>(support)), item.axis,
                       item.dimension, item.finish, item.bounds};
        std::memcpy(cursor + at * sizeof value, &value, sizeof value);
    };

    if (!roofClusters.empty()) {
        for (const auto &cl : roofClusters) {
            V3 dc = cl.centre - camera.eye;
            double h2 = dc.x * dc.x + dc.y * dc.y;
            double maxH = 64000. + cl.radius;
            if (h2 > maxH * maxH) {
                continue;
            }
            dc.z -= h2 * (.5 / 6371000.);
            double fc = dot(dc, camera.axes.forward);
            double clMpp = std::max(0., fc - cl.radius - 76.) * metresPerPixel;
            double shadowPad = (shadows && clMpp <= shadowCutoff) ? maxShadowPad(clMpp) : 0.;
            double env = cl.radius + shadowPad + 8.;
            if (fc + env < camera.nearPlane ||
                std::abs(dot(dc, camera.axes.right)) > fc * tx + env * sx ||
                std::abs(dot(dc, camera.axes.up)) > fc * ty + env * sy) {
                continue;
            }
            for (uint32_t k = 0; k < cl.count; ++k) {
                packBuilding(cl.first + k);
            }
        }
    } else {
        for (uint32_t idx = 0; idx < capacity; ++idx) {
            packBuilding(idx);
        }
    }

    uint32_t coarse = shadowCoarse;
    for (uint32_t idx : farNoShadow) {
        const auto &item = roofs[idx];
        Instance value{pack(item.anchor - camera.eye, std::bit_cast<float>(item.support)),
                       item.axis, item.dimension, item.finish, item.bounds};
        std::memcpy(cursor + coarse * sizeof value, &value, sizeof value);
        ++coarse;
    }

    uint32_t extras = 0;
    for (size_t i = 0; i < extensions.size(); ++i) {
        auto &e = extensions[i];
        V3 d = e.anchor - camera.eye;
        double horizontal = d.x * d.x + d.y * d.y;
        e.visible = false;
        e.shadowVisible = false;
        if (horizontal > 64000. * 64000.) {
            continue;
        }
        d.z -= horizontal * (.5 / 6371000.);
        double f = dot(d, camera.axes.forward);
        double eMpp = std::max(0., f - e.radius) * metresPerPixel;
        bool eShadow = shadows && e.dimension && eMpp <= deckShadowCutoff;
        double envelope = e.radius + (eShadow ? 76. : 0.);
        if ((e.maxPixelMetres > 0 && (f - envelope) * metresPerPixel > e.maxPixelMetres) ||
            f + envelope < camera.nearPlane ||
            std::abs(dot(d, camera.axes.right)) > f * tx + envelope * sx ||
            std::abs(dot(d, camera.axes.up)) > f * ty + envelope * sy) {
            continue;
        }
        e.visible = true;
        e.shadowVisible = eShadow;
        ++extras;
        Instance value{pack(e.anchor - camera.eye, e.centreZ), e.axis, e.dimension, 255u, e.offset};
        std::memcpy(cursor + (capacity + i) * sizeof value, &value, sizeof value);
    }

    // Pack instanced roadside infrastructure props grouped contiguously by mesh type.
    propBatches.fill({});
    uint32_t propOut = 0;
    if (!propClusters.empty()) {
        uint32_t writeAt = capacity + uint32_t(extensions.size());
        for (const auto &cl : propClusters) {
            V3 dc = cl.centre - camera.eye;
            double h2 = dc.x * dc.x + dc.y * dc.y;
            double maxDist = std::sqrt(double(cl.maxDist2)) + cl.radius;
            if (h2 > maxDist * maxDist) {
                continue;
            }
            dc.z -= h2 * (.5 / 6371000.);
            double fc = dot(dc, camera.axes.forward);
            double env = cl.radius + 4.;
            if (fc + env < camera.nearPlane ||
                std::abs(dot(dc, camera.axes.right)) > fc * tx + env * sx ||
                std::abs(dot(dc, camera.axes.up)) > fc * ty + env * sy) {
                continue;
            }
            uint16_t mesh = props[cl.first].mesh;
            if (mesh >= propMeshes) {
                continue;
            }
            if (!propBatches[mesh].count) {
                propBatches[mesh].offset = writeAt;
            }
            for (uint32_t k = 0; k < cl.count; ++k) {
                const auto &p = props[cl.first + k];
                V3 dp = p.anchor - camera.eye;
                double ph2 = dp.x * dp.x + dp.y * dp.y;
                if (ph2 > double(p.maxDist2)) {
                    continue;
                }
                dp.z -= ph2 * (.5 / 6371000.);
                double fp = dot(dp, camera.axes.forward);
                // A bright roadside pole narrower than a quarter pixel
                // otherwise aliases into a flashing highlight on the hillside.
                if (mesh >= 11 && fp * metresPerPixel > .47) continue;
                constexpr double pEnv = 10.;
                if (fp + pEnv < camera.nearPlane ||
                    std::abs(dot(dp, camera.axes.right)) > fp * tx + pEnv * sx ||
                    std::abs(dot(dp, camera.axes.up)) > fp * ty + pEnv * sy) {
                    continue;
                }
                // Equivalent gabled shadow volume, packed in villageMeasures units.
                uint32_t hull = 0;
                if (mesh >= 6 && mesh <= 9) hull = 19u | (9u << 8) | (14u << 16) | (10u << 24);
                if (mesh == 10) hull = 4u | (4u << 8) | (21u << 16) | (5u << 24);
                Instance value{pack(p.anchor - camera.eye, p.slope), p.axis, hull, propFinishTag, 0u};
                std::memcpy(cursor + writeAt * sizeof value, &value, sizeof value);
                ++writeAt;
                ++propBatches[mesh].count;
                ++propOut;
            }
        }
    }

    batches[0] = {0, coarse};
    batches[1] = {fine, capacity - fine};
    shadowBatches[0] = {0, shadowCoarse};
    shadowBatches[1] = {fine, capacity - fine};
    return coarse + capacity - fine + extras + propOut;
}
} // namespace fly

namespace fly {
namespace {
// Local position = (A*x, B*y, H*wall + R*rise) + offset. Negative wall
// anchors the cut to the foundation. The loft seam follows the actual roof.
struct Node {
    float x, y, h, r, dx, dy, dz;

    Node by(float m, float n, float z) const { return {x, y, h, r, dx + m, dy + n, dz + z}; }
};

struct Packed {
    uint32_t rule, scale, xy;
    float dz;
};

static_assert(sizeof(Packed) == 16);

enum Face : unsigned {
    side,
    gable,
    tiles,
    soffit,
    fascia,
    brick,
    cap,
    gutter,
    timber,
    footing,
    external,
    boards
};

enum Part : unsigned { full, hearth, porch, landing, firstTread };

enum Normal : unsigned { px, nx, py, ny, pz, nz, upY, downY, underY, underMinusY };

// Compact box mesh builder for instanced roadside infrastructure templates.
struct PropMeshBuilder {
    Structure mesh;

    void quad(V3 a, V3 b, V3 c, V3 d, V3 rgb, Surface mat, double ao) {
        V3 n = unit(cross(b - a, c - a), zenith);
        uint16_t base = uint16_t(mesh.vertices.size());
        mesh.vertices.push_back({a, n, rgb, mat, ao});
        mesh.vertices.push_back({b, n, rgb, mat, ao});
        mesh.vertices.push_back({c, n, rgb, mat, ao});
        mesh.vertices.push_back({d, n, rgb, mat, ao});
        mesh.indices.insert(mesh.indices.end(),
                            {base, uint16_t(base + 1), uint16_t(base + 2), base,
                             uint16_t(base + 2), uint16_t(base + 3)});
    }

    void box(V3 lo, V3 hi, V3 rgb, Surface mat, double ao = 0.92, bool bottom = false) {
        V3 a{lo.x, lo.y, lo.z}, b{hi.x, lo.y, lo.z}, c{hi.x, hi.y, lo.z}, d{lo.x, hi.y, lo.z};
        V3 e{lo.x, lo.y, hi.z}, f{hi.x, lo.y, hi.z}, g{hi.x, hi.y, hi.z}, h{lo.x, hi.y, hi.z};
        quad(a, b, f, e, rgb, mat, ao * 0.94);
        quad(b, c, g, f, rgb, mat, ao * 0.96);
        quad(c, d, h, g, rgb, mat, ao * 0.94);
        quad(d, a, e, h, rgb, mat, ao * 0.96);
        quad(e, f, g, h, rgb, mat, ao);
        if (bottom) {
            quad(d, c, b, a, rgb, mat, ao * 0.65);
        }
    }
};

std::array<Structure, Villages::propMeshes> buildPropTemplates() {
    std::array<Structure, Villages::propMeshes> out;

    // 0: Norwegian creosote-brown wooden utility/power pole with steel crossarm and insulators.
    {
        PropMeshBuilder b;
        constexpr V3 creosote{.095, .062, .038};
        constexpr V3 galv{.26, .27, .265};
        constexpr V3 ceramic{.08, .085, .09};
        // Main wooden shaft (tapered in two stages for clean silhouette, embedded -1.2 m).
        b.box({-.115, -.115, -1.2}, {.115, .115, 4.2}, creosote, Surface::wood, 0.88);
        b.box({-.095, -.095, 4.2}, {.095, .095, 8.35}, creosote, Surface::wood, 0.93);
        // Galvanized crossarm perpendicular to road (+Y/-Y).
        b.box({-.055, -1.05, 7.62}, {.055, 1.05, 7.76}, galv, Surface::steel, 0.95, true);
        // Diagonal brace struts.
        b.box({-.03, -.58, 7.12}, {.03, .58, 7.22}, galv, Surface::steel, 0.85, true);
        // Three ceramic bell insulators atop the crossarm.
        for (double y : {-.86, 0., .86}) {
            b.box({-.048, y - .048, 7.76}, {.048, y + .048, 7.98}, ceramic, Surface::concrete, 0.92);
        }
        out[0] = std::move(b.mesh);
    }

    // 1: Iconic Norwegian roadside orange snow pole (brøytestikke) with white reflector collar.
    {
        PropMeshBuilder b;
        constexpr V3 orange{.62, .135, .022};
        constexpr V3 reflector{.86, .87, .84};
        b.box({-.038, -.038, -.65}, {.038, .038, 1.66}, orange, Surface::steel, 0.94);
        b.box({-.044, -.044, 1.66}, {.044, .044, 1.94}, reflector, Surface::steel, 0.98);
        b.box({-.038, -.038, 1.94}, {.038, .038, 2.12}, orange, Surface::steel, 0.96);
        out[1] = std::move(b.mesh);
    }

    // 2: Traditional Norwegian wooden roadside bus shelter (busskur), open toward -Y (road).
    {
        PropMeshBuilder b;
        constexpr V3 pad{.18, .175, .165};
        constexpr V3 red{.205, .040, .028};
        constexpr V3 trim{.58, .56, .49};
        constexpr V3 bench{.22, .145, .085};
        constexpr V3 roof{.075, .082, .092};
        // Concrete slab footing embedded into roadside bank.
        b.box({-1.65, -.95, -.95}, {1.65, .95, .08}, pad, Surface::concrete, 0.84);
        // Rear wall (+Y) and two side walls (-X, +X).
        b.box({-1.52, .74, .08}, {1.52, .88, 2.25}, red, Surface::wood, 0.88);
        b.box({-1.58, -.82, .08}, {-1.44, .88, 2.25}, red, Surface::wood, 0.90);
        b.box({1.44, -.82, .08}, {1.58, .88, 2.25}, red, Surface::wood, 0.90);
        // Corner white timber trim posts & front header beam.
        b.box({-1.60, -.86, .08}, {-1.42, -.72, 2.28}, trim, Surface::wood, 0.94);
        b.box({1.42, -.86, .08}, {1.60, -.72, 2.28}, trim, Surface::wood, 0.94);
        b.box({-1.62, -.86, 2.12}, {1.62, -.72, 2.28}, trim, Surface::wood, 0.92, true);
        // Interior wooden waiting bench.
        b.box({-1.36, .28, .44}, {1.36, .72, .52}, bench, Surface::wood, 0.72, true);
        // Overhanging pitched roof (sloping back to front).
        V3 fl{-1.86, -1.16, 2.38}, fr{1.86, -1.16, 2.38};
        V3 bl{-1.86, 1.12, 2.18}, br{1.86, 1.12, 2.18};
        V3 d{0., 0., .13};
        b.quad(fl + d, fr + d, br + d, bl + d, roof, Surface::steel, 0.97);
        b.quad(fl, fr, fr + d, fl + d, trim, Surface::wood, 0.95);
        b.quad(br, bl, bl + d, br + d, trim, Surface::wood, 0.85);
        b.quad(bl, fl, fl + d, bl + d, trim, Surface::wood, 0.92);
        b.quad(fr, br, br + d, fr + d, trim, Surface::wood, 0.92);
        b.quad(bl, br, fr, fl, {.14, .11, .08}, Surface::wood, 0.55);
        out[2] = std::move(b.mesh);
    }

    // 3: Weathered timber farm pasture fence section (6 m span along X, tilts with terrain slope).
    {
        PropMeshBuilder b;
        constexpr V3 post{.145, .118, .085};
        constexpr V3 rail{.185, .152, .112};
        for (double x : {-2.0, 0.0, 2.0}) {
            b.box({x - .065, -.065, -.85}, {x + .065, .065, 1.12}, post, Surface::wood, 0.88);
        }
        b.box({-3.0, -.035, .52}, {3.0, .035, .64}, rail, Surface::wood, 0.92, true);
        b.box({-3.0, -.035, .90}, {3.0, .035, 1.02}, rail, Surface::wood, 0.95, true);
        out[3] = std::move(b.mesh);
    }

    // 4: Weathered timber fjord jetty / pier (7.5 m along +X into water with deep pilings).
    {
        PropMeshBuilder b;
        constexpr V3 piling{.075, .055, .038};
        constexpr V3 deck{.195, .168, .128};
        constexpr V3 stringer{.125, .095, .068};
        for (double x : {.9, 3.8, 6.7}) {
            for (double y : {-1.02, 1.02}) {
                b.box({x - .11, y - .11, -3.8}, {x + .11, y + .11, .04}, piling, Surface::wood,
                      0.78);
            }
        }
        // Longitudinal stringers under the deck.
        b.box({-.45, -1.06, -.16}, {7.25, -.88, .0}, stringer, Surface::wood, 0.72, true);
        b.box({-.45, .88, -.16}, {7.25, 1.06, .0}, stringer, Surface::wood, 0.72, true);
        // Timber plank deck & end mooring bollards.
        b.box({-.55, -1.24, .0}, {7.35, 1.24, .11}, deck, Surface::wood, 0.95, true);
        for (double y : {-.98, .98}) {
            b.box({6.85, y - .10, .11}, {7.07, y + .10, .64}, piling, Surface::wood, 0.92);
        }
        out[4] = std::move(b.mesh);
    }

    // 5: Classic Norwegian granite roadside guard stone (stabbestein).
    {
        PropMeshBuilder b;
        constexpr V3 granite{.34, .335, .315};
        constexpr V3 capStone{.40, .395, .37};
        b.box({-.20, -.16, -.75}, {.20, .16, .80}, granite, Surface::concrete, 0.92);
        b.box({-.17, -.13, .80}, {.17, .13, .89}, capStone, Surface::concrete, 0.97);
        out[5] = std::move(b.mesh);
    }
    // Parked estate cars. A sloping windscreen joins the hood and cabin.
    constexpr V3 paint[]{{.63,.65,.64},{.15,.18,.22},{.25,.033,.025},{.028,.062,.105}};
    constexpr V3 glass{.032,.057,.073}, tyre{.012,.013,.015}, alloy{.25,.26,.27};
    for (unsigned i = 0; i < 4; ++i) {
        PropMeshBuilder b;
        V3 body = paint[i];
        b.box({-2.13,-.87,.28},{2.13,.87,.88},body,Surface::steel);
        b.box({-1.83,-.80,.88},{.70,.80,1.43},glass,Surface::steel);
        b.box({-1.8,-.81,1.43},{.75,.81,1.51},body,Surface::steel);
        b.quad({1.39,-.81,.88},{1.39,.81,.88},{.70,.80,1.44},{.70,-.80,1.44},
               glass,Surface::steel,1.);
        for (double side : {-1.,1.}) {
            double y = side*.81;
            b.box({-.61,y-.02,.88},{-.51,y+.02,1.44},body,Surface::steel);
            b.box({2.12,y*.8-.17,.60},{2.15,y*.8+.17,.78},{.68,.67,.56},Surface::steel);
            b.box({-2.15,y*.8-.16,.57},{-2.12,y*.8+.16,.82},{.51,.01,.004},Surface::steel);
            for (double x : {-1.43,1.43}) {
                for (int j=0;j<10;++j) {
                    double a=j*pi/5., c=(j+1)*pi/5.;
                    auto rim=[&](double angle,double r,double dy) {
                        return V3{x+r*std::cos(angle),y+dy,.30+r*std::sin(angle)};
                    };
                    b.quad(rim(a,.32,-.11),rim(a,.32,.11),rim(c,.32,.11),rim(c,.32,-.11),
                           tyre,Surface::asphalt,.76);
                    double t=side*.11;
                    b.quad(rim(a,.32,t),rim(c,.32,t),rim(c,.18,t),rim(a,.18,t),tyre,Surface::asphalt,.86);
                    b.quad(rim(a,.18,t),rim(c,.18,t),rim(c,0.,t),rim(a,0.,t),alloy,Surface::steel,.91);
                }
            }
        }
        out[6+i] = std::move(b.mesh);
    }
    {
        PropMeshBuilder b;
        for (double y : {-.105,.105}) {
            b.box({-y-.08,y-.075,-.04},{-y+.08,y+.075,.86},{.035,.053,.077},Surface::asphalt);
            b.box({y-.08,2*y-.055,.76},{y+.08,2*y+.055,1.37},{.28,.085,.027},Surface::wood);
        }
        b.box({-.14,-.18,.79},{.14,.18,1.41},{.35,.098,.032},Surface::wood);
        b.box({-.1,-.1,1.41},{.13,.1,1.66},{.39,.222,.14},Surface::wood);
        b.box({-.11,-.11,1.6},{.11,.11,1.7},tyre,Surface::asphalt);
        out[10] = std::move(b.mesh);
    }
    for (int i : {11,12}) {
        PropMeshBuilder b;
        b.box({-.067,-.067,-.55},{.067,.067,i==11?6.5:2.6},alloy,Surface::steel);
        if (i==11) {
            b.box({-.05,-1.34,6.39},{.05,.05,6.49},alloy,Surface::steel);
            b.box({-.17,-1.75,6.31},{.17,-1.14,6.48},glass,Surface::steel,1.,true);
            b.box({-.135,-1.71,6.27},{.135,-1.18,6.32},{.72,.72,.68},Surface::steel,1.,true);
        } else {
            b.box({-.075,-.35,1.95},{.075,.35,2.65},{.023,.085,.29},Surface::steel);
            b.box({-.08,-.24,2.25},{.08,.24,2.35},{.8,.8,.8},Surface::steel);
        }
        out[i] = std::move(b.mesh);
    }


    return out;
}

struct Pattern {
    std::vector<Packed> corners;
    std::vector<uint16_t> indices;
    Part part = full;
    bool detail{};

    static uint32_t weight(float x) { return uint8_t(std::lround(127 * x)); }

    uint16_t corner(Node p, Normal n, Face mat) {
        if (corners.size() >= 65535) {
            throw std::runtime_error("Building template too large");
        }
        uint32_t rule =
            unsigned(mat) | (unsigned(n) << 4) | (unsigned(part) << 8) | (unsigned(detail) << 12);
        uint32_t scale =
            weight(p.x) | (weight(p.y) << 8) | (weight(p.h) << 16) | (weight(p.r) << 24);
        uint32_t xy = snorm(p.dx * .125f) | (snorm(p.dy * .125f) << 16);
        corners.push_back({rule, scale, xy, p.dz});
        return uint16_t(corners.size() - 1);
    }

    void tri(Face mat, Normal n, Node a, Node b, Node c) {
        indices.push_back(corner(a, n, mat));
        indices.push_back(corner(b, n, mat));
        indices.push_back(corner(c, n, mat));
    }

    void quad(Face mat, Normal n, Node a, Node b, Node c, Node d) {
        auto i = corner(a, n, mat), j = corner(b, n, mat), k = corner(c, n, mat),
             l = corner(d, n, mat);
        indices.insert(indices.end(), {i, j, k, i, k, l});
    }

    // Axis aligned volumes have two opposite corners. No bottom on shapes
    // whose bases are buried in the terrain or roof.
    void box(Face mat, Node lo, Node hi, bool bottom = true) {
        auto cornerAt = [&](int i, int j, int k) {
            const auto &x = i ? hi : lo;
            const auto &y = j ? hi : lo;
            const auto &z = k ? hi : lo;
            return Node{x.x, y.y, z.h, z.r, x.dx, y.dy, z.dz};
        };
        auto a = cornerAt(0, 0, 0), b = cornerAt(1, 0, 0), c = cornerAt(1, 1, 0),
             d = cornerAt(0, 1, 0);
        auto e = cornerAt(0, 0, 1), f = cornerAt(1, 0, 1), g = cornerAt(1, 1, 1),
             h = cornerAt(0, 1, 1);
        quad(mat, ny, a, b, f, e);
        quad(mat, px, b, c, g, f);
        quad(mat, py, c, d, h, g);
        quad(mat, nx, d, a, e, h);
        quad(mat, pz, e, f, g, h);
        if (bottom) {
            quad(mat, nz, d, c, b, a);
        }
    }

    Villages::Extension extend(const village::Structure &mesh) {
        if (mesh.vertices.empty() || mesh.vertices.size() > 65536 || mesh.indices.empty() ||
            mesh.indices.size() % 3 || mesh.indices.size() > UINT32_MAX - indices.size()) {
            throw std::runtime_error("Bad settlement extension");
        }
        auto vertexOffset = int32_t(corners.size());
        auto start = uint32_t(indices.size());
        double radius = 0;
        auto pigment = [](double v) {
            if (!(v >= 0 && v <= 1)) {
                throw std::runtime_error("Bad settlement colour");
            }
            return uint32_t(std::lround(255 * std::sqrt(v)));
        };
        for (auto &x : mesh.vertices) {
            V3 p = x.position, n = unit(x.normal, zenith);
            if (!(std::abs(p.x) <= 64 && std::abs(p.y) <= 64 && std::abs(p.z) <= 512) ||
                x.material > village::Surface::wood ||
                !(norm2(x.normal) > .001 && norm2(x.normal) < 10.)) {
                throw std::runtime_error("Bad settlement vertex");
            }
            radius = std::max(radius, norm2(p));
            uint32_t rule = 10u | (unsigned(x.material) << 4) | (weight(n.x) << 8) |
                            (weight(n.y) << 16) | (weight(n.z) << 24);
            uint32_t position = snorm(p.x / 64.) | (snorm(p.y / 64.) << 16);
            uint32_t dye = pigment(x.linear.x) | (pigment(x.linear.y) << 8) |
                           (pigment(x.linear.z) << 16) | (pigment(x.occlusion) << 24);
            corners.push_back({rule, position, dye, float(p.z)});
        }
        for (auto i : mesh.indices) {
            if (i >= mesh.vertices.size()) {
                throw std::runtime_error("Bad settlement triangle");
            }
            indices.push_back(i);
        }
        Villages::Extension extension{mesh.origin,
                                      float(std::sqrt(radius) + .25),
                                      vertexOffset,
                                      {start, uint32_t(mesh.indices.size())}};
        auto &deck = mesh.deck;
        extension.maxPixelMetres = mesh.maxPixelMetres;
        if (deck.halfLength > 0) {
            if (!(deck.halfLength <= 31.875 && deck.halfWidth > 0 && deck.halfWidth <= 31.875 &&
                  deck.thickness > 0 && deck.thickness <= 15.9375 && std::isfinite(deck.angle) &&
                  std::abs(deck.centre.x) <= 64 && std::abs(deck.centre.y) <= 64 &&
                  std::abs(deck.centre.z) <= 512)) {
                throw std::runtime_error("Bad settlement shadow box");
            }
            extension.axis = snorm(std::cos(deck.angle)) | (snorm(std::sin(deck.angle)) << 16);
            extension.dimension = uint32_t(std::lround(8 * deck.halfLength)) |
                                  (uint32_t(std::lround(8 * deck.halfWidth)) << 8) |
                                  (uint32_t(std::lround(16 * deck.thickness)) << 16);
            extension.offset = snorm(deck.centre.x / 64.) | (snorm(deck.centre.y / 64.) << 16);
            extension.centreZ = float(deck.centre.z);
        }
        return extension;
    }

    void mass() {
        constexpr float inset = .29f;
        auto inner = [](float x, float y, float h = 1.f) {
            return Node{x, y, h, 0, -inset * x, -inset * y, 0};
        };
        for (float s : {-1.f, 1.f}) {
            quad(side, s > 0 ? py : ny, inner(s, s, -1), inner(-s, s, -1), inner(-s, s),
                 inner(s, s));
            auto n = s > 0 ? px : nx;
            quad(gable, n, inner(s, -s, -1), inner(s, s, -1), inner(s, s), inner(s, -s));
            tri(gable, n, inner(s, -s), inner(s, s), inner(s, 0));
            Node a{-s, s, 1, 0}, b{s, s, 1, 0}, c{s, 0, 1, 1}, d{-s, 0, 1, 1};
            quad(tiles, s > 0 ? upY : downY, b, a, d, c);
            auto lower = [](Node p) { return p.by(0, 0, -.17f); };
            quad(soffit, s > 0 ? underY : underMinusY, lower(a), lower(b), lower(c), lower(d));
            quad(fascia, s > 0 ? py : ny, lower(b), lower(a), a, b);
            quad(fascia, n, lower(c), lower(b), b, c);
            quad(fascia, s > 0 ? nx : px, lower(a), lower(d), d, a);
        }
        part = hearth;
        Node chimney{.36f, .12f, 1, 1};
        box(brick, chimney.by(-.25f, -.21f, -1.7f), chimney.by(.25f, .21f, .9f), false);
        part = full;
    }

    void mouldings() {
        detail = true;
        part = hearth;
        Node chimney{.36f, .12f, 1, 1};
        box(cap, chimney.by(-.31f, -.27f, .87f), chimney.by(.31f, .27f, .985f));
        box(cap, chimney.by(-.13f, -.13f, .98f), chimney.by(.13f, .13f, 1.14f), false);
        part = full;
        box(cap, {-1, 0, 1, 1, 0, -.083f, -.085f}, {1, 0, 1, 1, 0, .083f, .054f}, false);
        for (float s : {-1.f, 1.f}) {
            Node left{-1, s, 1, 0}, right{1, s, 1, 0};
            box(gutter, left.by(.025f, .045f * s - .065f, -.185f),
                right.by(-.025f, .045f * s + .065f, -.08f));
            Node pipe{s, s, 1, 0, -.55f * s, -.22f * s, 0};
            Node low = pipe;
            low.h = -1;
            box(gutter, low.by(-.042f, -.045f, 0), pipe.by(.042f, .045f, -.14f), false);
            box(gutter, pipe.by(-.042f, std::min(.27f * s, 0.f) - .045f, -.19f),
                pipe.by(.042f, std::max(.27f * s, 0.f) + .045f, -.11f));
        }
        part = porch;
        Node door{0, -1, 0, 0};
        box(timber, door.by(-1.36f, -1.06f, 2.29f), door.by(1.36f, .32f, 2.45f));
        box(cap, door.by(-1.43f, -1.1f, 2.45f), door.by(1.43f, .34f, 2.52f));
        for (float s : {-1.f, 1.f}) {
            box(timber, door.by(s * 1.14f - .065f, -.93f, .14f),
                door.by(s * 1.14f + .065f, -.8f, 2.31f), false);
        }
        part = landing;
        Node low = door;
        low.h = -1;
        box(footing, low.by(-1.21f, -.995f, 0), door.by(1.21f, .33f, .055f), false);
        box(boards, door.by(-1.28f, -1.05f, .046f), door.by(1.28f, .33f, .175f));
        // A part index selects the tread. The terminal tread lies on
        // the measured crossfall and the intermediate ones tilt gradually.
        for (unsigned i = 0; i < 8; i++) {
            part = Part(unsigned(firstTread) + i);
            auto left = low.by(-.715f, -1, 0), right = low.by(.715f, -1, 0);
            auto a = door.by(-.715f, -1, 0), b = door.by(.715f, -1, 0);
            auto c = b.by(0, 1, 0), d = a.by(0, 1, 0);
            quad(footing, pz, a, b, c, d);
            quad(footing, ny, left, right, b, a);
            quad(footing, px, right, right.by(0, 1, 0), c, b);
            quad(footing, nx, left.by(0, 1, 0), left, a, d);
        }
        part = landing;
        for (float sign : {-1.f, 1.f}) {
            float x = 1.14f * sign;
            box(timber, door.by(x - .058f, -.947f, .973f), door.by(x + .058f, .34f, 1.05f));
            box(timber, door.by(x - .041f, -.91f, .252f), door.by(x + .041f, .34f, .33f), false);
            for (int j = 0; j < 5; ++j) {
                float y = -.866f + .23f * j;
                float r = j ? .031f : .064f;
                box(timber, door.by(x - r, y - r, j ? .327f : .172f), door.by(x + r, y + r, .975f),
                    false);
            }
        }
        part = full;
    }
};
} // namespace

void Villages::settle(const Gpu &gpu, const Terrain &field, const ContactLakes &lakes,
                      Survey &land) {
    std::vector<village::Enclosure> boxes;
    std::vector<village::Meadow> fields;
    land.planted.clear();
    populate(field, roofs, roofClusters, &boxes, &lakes, stairs, &props, &propClusters, access,
             &fields, &land);
    farNoShadow.reserve(roofs.size());
    land.clearance = village::makeClearance(boxes, fields);
    access.parcels = uint32_t(fields.size());
    access.bytes = uint32_t(land.clearance.size() * sizeof(uint32_t));
    cover.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, land.clearance.data(), access.bytes);
    std::stable_sort(land.planted.begin(), land.planted.end(),
                     [](auto &a, auto &b) { return a.key < b.key; });
    access.planted = uint32_t(land.planted.size());
}

void Villages::create(const Gpu &gpu, Binding scene, const Image &shadow, const Image &cloudShade,
                      const Image &scatter, const Image &through, const Image &grove,
                      const Image &aircraft, std::span<const village::Structure> structures,
                      const Image *cloudLayer) {
    extensions.clear();
    if (roofs.empty() && structures.empty() && props.empty()) {
        return;
    }
    Pattern pattern;
    pattern.mass();
    ranges[0] = {0, uint32_t(pattern.indices.size())};
    pattern.mouldings();
    ranges[1] = {0, uint32_t(pattern.indices.size())};
    // Eight vertices of the light's receiver volume. The shader expands its
    // horizontal bounds by the projected length of the solar ray.
    pattern.indices.insert(pattern.indices.end(),
                           {2, 3, 1, 2, 1, 0, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                            1, 3, 7, 1, 7, 5, 3, 2, 6, 3, 6, 7, 2, 0, 4, 2, 4, 6});
    for (auto &extra : structures) {
        extensions.push_back(pattern.extend(extra));
    }
    if (!props.empty()) {
        auto templates = buildPropTemplates();
        for (unsigned m = 0; m < propMeshes; ++m) {
            auto ext = pattern.extend(templates[m]);
            propVertexOffsets[m] = ext.firstVertex;
            propRanges[m] = ext.indices;
        }
    }
    if (pattern.indices.size() % 2) {
        pattern.indices.push_back(0);
    }
    indexOffset = pattern.corners.size() * sizeof(Packed);
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    pattern.corners.data(), indexOffset, pattern.indices.data(),
                    pattern.indices.size() * sizeof(uint16_t));
    VkDeviceSize alignment = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride = ((roofs.size() + extensions.size() + props.size()) * sizeof(Instance) + alignment - 1) &
             ~(alignment - 1);
    instances.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto mesh = storage(geometry);
    mesh.buffer.range = indexOffset;
    point = gpu.nearest;
    useCloudLayer = cloudLayer != nullptr;
    Binding clouds = slot(7, texture(cloudLayer ? *cloudLayer : cloudShade, gpu.linear));
    shade.graphics(
        gpu, "villages_shadow.vert", "villages_shadow.frag",
        {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_UNDEFINED, VK_CULL_MODE_FRONT_BIT, false, true},
        {scene, texture(shadow, point), storage(instances, stride), texture(shadow, gpu.repeat),
         texture(cloudShade, gpu.repeat), texture(scatter, gpu.linear), clouds},
        sizeof(F4));
    surface.graphics(gpu, "villages.vert", "villages.frag", {VK_FORMAT_R16G16B16A16_SFLOAT},
                     {scene, mesh, storage(instances, stride), texture(shadow, gpu.repeat),
                      texture(cloudShade, gpu.repeat), texture(scatter, gpu.linear),
                      texture(through, gpu.linear), clouds, texture(aircraft, point),
                      slot(31, texture(grove, point))},
                     sizeof(F4));
}

uint32_t Villages::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                        Image &depth, double density, double clearanceSquared) {
    if (roofs.empty() && extensions.empty() && props.empty()) {
        return 0;
    }
    auto size = hdr.extent;
    auto visible = packVisible(camera, size, static_cast<char *>(instances.ptr) + frame * stride,
                               density, clearanceSquared);
    if (!visible) {
        return 0;
    }
    F4 pixel{1.f / size.width, 1.f / size.height,
             float(2. * std::tan(camera.verticalFov * .5) / size.height), float(useCloudLayer)};
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    if (shadows) {
        bool anyShadow = shadowBatches[0].count || shadowBatches[1].count;
        for (unsigned m = 6; m <= 10; ++m) {
            anyShadow |= propBatches[m].count != 0;
        }
        if (!anyShadow) {
            for (const auto &e : extensions) {
                if (e.shadowVisible) {
                    anyShadow = true;
                    break;
                }
            }
        }
        if (anyShadow) {
            if (receivers[frame] != depth.view) {
                VkDescriptorImageInfo target{point, depth.view, sampled.layout};
                VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                write.dstSet = shade.sets[frame];
                write.dstBinding = 1;
                write.descriptorCount = 1;
                write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                write.pImageInfo = &target;
                vkUpdateDescriptorSets(shade.device, 1, &write, 0, nullptr);
                receivers[frame] = depth.view;
            }
            if (depth.use.layout != sampled.layout) {
                depth.transition(cmd, sampled);
            }
            beginDrawing(cmd, &hdr, nullptr, false);
            shade.bind(cmd, frame, &pixel);
            for (unsigned m = 6; m <= 10; ++m) {
                const auto &batch = propBatches[m];
                if (batch.count) {
                    vkCmdDrawIndexed(cmd, 36, batch.count, ranges[1].count, 0, batch.offset);
                }
            }
            for (auto &batch : shadowBatches) {
                if (batch.count) {
                    vkCmdDrawIndexed(cmd, 36, batch.count, ranges[1].count, 0, batch.offset);
                }
            }
            for (size_t i = 0; i < extensions.size(); ++i) {
                auto &e = extensions[i];
                if (e.shadowVisible) {
                    vkCmdDrawIndexed(cmd, 36, 1, ranges[1].count, 0, uint32_t(roofs.size() + i));
                }
            }
            vkCmdEndRendering(cmd);
        }
    }
    beginDrawing(cmd, &hdr, &depth, false);
    surface.bind(cmd, frame, &pixel);
    for (int lod = levels - 1; lod >= 0; --lod) {
        if (auto count = batches[lod].count) {
            vkCmdDrawIndexed(cmd, ranges[lod].count, count, ranges[lod].start, 0,
                             batches[lod].offset);
        }
    }
    for (size_t i = 0; i < extensions.size(); ++i) {
        auto &e = extensions[i];
        if (e.visible) {
            vkCmdDrawIndexed(cmd, e.indices.count, 1, e.indices.start, e.firstVertex,
                             uint32_t(roofs.size() + i));
        }
    }
    for (unsigned m = 0; m < propMeshes; ++m) {
        if (auto count = propBatches[m].count) {
            vkCmdDrawIndexed(cmd, propRanges[m].count, count, propRanges[m].start,
                             propVertexOffsets[m], propBatches[m].offset);
        }
    }
    vkCmdEndRendering(cmd);
    return visible;
}
} // namespace fly
