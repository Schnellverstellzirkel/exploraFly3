#include "lanes.hpp"
#include "lanes_profiles.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <zstd.h>

namespace fly {
namespace lanes {
static_assert(std::endian::native == std::endian::little);

void validate(std::span<const uint32_t> words) {
    if (words.size() < roots || words.size() % 2 || words.size_bytes() > maxBytes) {
        throw std::runtime_error("Invalid lane table size");
    }
    // Require canonical, densely packed pages and lists. No unchecked offset
    // from disk can become a storage-buffer address in the ground pass.
    size_t pages = 0;
    for (uint32_t item : words.first(roots)) {
        if (item != 0 && ((item >> 16) == 0 || (item & 65535) != pages++)) {
            throw std::runtime_error("Invalid lane page");
        }
    }
    size_t cursor = roots + 16 * pages;
    if (cursor > words.size()) {
        throw std::runtime_error("Truncated lane pages");
    }
    size_t tile = roots;
    for (uint32_t item : words.first(roots)) {
        if (!item) {
            continue;
        }
        unsigned mask = item >> 16;
        for (int k = 0; k < 16; ++k) {
            uint32_t header = words[tile++];
            uint32_t count = header & 255;
            if (((mask >> k) & 1) != (count != 0) || (count && (header >> 8) != cursor / 2)) {
                throw std::runtime_error("Invalid lane reference");
            }
            cursor += 2 * count;
        }
    }
    if (cursor != words.size()) {
        throw std::runtime_error("Invalid lane payload");
    }
    for (size_t i = tile; i < cursor; i += 2) {
        if (((words[i] >> 22) & 255) == 0 || !((words[i] ^ words[i + 1]) & 0x3fffff)) {
            throw std::runtime_error("Degenerate lane segment");
        }
    }
}

std::vector<uint32_t> read(const char *path) {
    auto close = [](FILE *f) { std::fclose(f); };
    std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
    if (!f || std::fseek(f.get(), 0, SEEK_END)) {
        throw std::runtime_error("Missing lane table");
    }
    long size = std::ftell(f.get());
    std::rewind(f.get());
    uint32_t header[2]{};
    if (size <= 8 || size_t(size) > ZSTD_compressBound(maxBytes) + 8 ||
        std::fread(header, 1, 8, f.get()) != 8 || header[0] != magic || header[1] > maxBytes / 4 ||
        header[1] < roots) {
        throw std::runtime_error("Invalid lane table header");
    }
    std::vector<uint32_t> words(header[1]);
    std::vector<uint8_t> in(size - 8);
    if (std::fread(in.data(), 1, in.size(), f.get()) != in.size() ||
        ZSTD_decompress(words.data(), words.size() * 4, in.data(), in.size()) != words.size() * 4) {
        throw std::runtime_error("Corrupt lane table");
    }
    validate(words);
    return words;
}

double clearance(std::span<const uint32_t> words, int region, double x, double y) {
    if (unsigned(region) > 1 || !(x >= 0 && x < 40960 && y >= 0 && y < 40960)) {
        return 6.;
    }
    unsigned u = unsigned(x) >> 5, v = unsigned(y) >> 5;
    uint32_t page = words[(region * rootSide + (v >> 2)) * rootSide + (u >> 2)];
    unsigned cell = (v & 3) * 4 + (u & 3);
    if (!(page & (65536u << cell))) {
        return 6.;
    }
    uint32_t header = words[roots + (page & 65535) * 16 + cell];
    auto links = words.subspan((header >> 8) * 2, (header & 255) * 2);
    // Work in the exact 1/32 m coordinate lattice until the final result.
    x = (x - 32 * u + 16) * 32;
    y = (y - 32 * v + 16) * 32;
    double gap = 6. * 32.;
    for (size_t i = 0; i < links.size(); i += 2) {
        uint32_t a = links[i], b = links[i + 1];
        if ((a & b) >> 31) {
            continue; // Kinds 6 and 7 are reserved for streams.
        }
        double ax = a & 2047, ay = (a >> 11) & 2047;
        double dx = (b & 2047) - ax, dy = ((b >> 11) & 2047) - ay;
        double rx = x - ax, ry = y - ay;
        double t = std::clamp((rx * dx + ry * dy) / (dx * dx + dy * dy), 0., 1.);
        rx -= t * dx;
        ry -= t * dy;
        gap = std::min(gap, std::sqrt(rx * rx + ry * ry) - ((a >> 22) & 255) * .8);
    }
    return gap * (1. / 32.);
}

namespace {
// Self-contained lake flood mask matching engine/lakes.cpp so targets that link
// lanes.o without lakes.o or terrain.o remain self-contained.
struct TileWater {
    const uint16_t *values{};
    int stride{};
    int ox{}, oy{}; // atlas sample offset of this 4096x4096 tile
    std::vector<uint64_t> lake;
    bool present{};

    static bool bit(const std::vector<uint64_t> &bits, int x, int y) {
        size_t id = size_t(y) * gridSide + x;
        return (bits[id >> 6] >> (id & 63)) & 1;
    }

    static void setBit(std::vector<uint64_t> &bits, int x, int y) {
        size_t id = size_t(y) * gridSide + x;
        bits[id >> 6] |= uint64_t(1) << (id & 63);
    }

    uint16_t code(int x, int y) const { return values[(oy + y) * stride + (ox + x)]; }

    void build(const Terrain &field, int tileX, int tileY) {
        values = field.values.data();
        stride = field.width;
        ox = tileX * gridSide;
        oy = tileY * gridSide;
        present = true;

        constexpr size_t words = (size_t(gridSide) * gridSide + 63) / 64;
        std::vector<uint64_t> seen(words, 0);
        lake.assign(words, 0);

        struct Span {
            int y, l, r;
        };
        std::vector<Span> runs;
        runs.reserve(4096);

        auto marked = [&](int x, int y) { return bit(seen, x, y); };
        auto markRun = [&](int y, int l, int r) {
            size_t base = size_t(y) * gridSide;
            int a = l;
            while (a < r) {
                size_t id = base + a;
                int n = std::min(64 - int(id & 63), r - a);
                seen[id >> 6] |= (~uint64_t(0) >> (64 - n)) << (id & 63);
                a += n;
            }
        };

        auto grow = [&](int sx, int sy) {
            if (marked(sx, sy)) {
                return;
            }
            const int seedCode = code(sx, sy);
            int cells = 0, x0 = sx, x1 = sx, y0 = sy, y1 = sy;
            auto isFree = [&](int x, int y) {
                return unsigned(int(code(x, y)) - seedCode + 3) <= 6 && !marked(x, y);
            };
            runs.clear();
            auto expand = [&](int row, int a, int end) {
                while (a < end) {
                    if (!isFree(a, row)) {
                        ++a;
                        continue;
                    }
                    int l = a;
                    while (l > 0 && isFree(l - 1, row)) {
                        --l;
                    }
                    ++a;
                    while (a < gridSide && isFree(a, row)) {
                        ++a;
                    }
                    markRun(row, l, a);
                    cells += a - l;
                    x0 = std::min(x0, l);
                    x1 = std::max(x1, a - 1);
                    y0 = std::min(y0, row);
                    y1 = std::max(y1, row);
                    runs.push_back({row, l, a});
                }
            };
            expand(sy, sx, sx + 1);
            for (size_t i = 0; i < runs.size(); ++i) {
                Span s = runs[i];
                if (s.y > 0) {
                    expand(s.y - 1, s.l, s.r);
                }
                if (s.y + 1 < gridSide) {
                    expand(s.y + 1, s.l, s.r);
                }
            }
            if (cells < 256 || x1 - x0 < 5 || y1 - y0 < 5) {
                return;
            }
            bool flat = false;
            for (const Span &s : runs) {
                if (s.y <= 0 || s.y + 1 >= gridSide) {
                    continue;
                }
                int lo = std::max(1, s.l), hi = std::min(gridSide - 1, s.r);
                for (int x = lo; x < hi; ++x) {
                    uint16_t c = code(x, s.y);
                    if (c == code(x - 1, s.y) && c == code(x + 1, s.y) && c == code(x, s.y - 1) &&
                        c == code(x, s.y + 1) && c == code(x - 1, s.y - 1) &&
                        c == code(x + 1, s.y - 1) && c == code(x - 1, s.y + 1) &&
                        c == code(x + 1, s.y + 1)) {
                        flat = true;
                        break;
                    }
                }
                if (flat) {
                    break;
                }
            }
            if (!flat) {
                return;
            }
            for (const Span &s : runs) {
                size_t base = size_t(s.y) * gridSide;
                int a = s.l;
                while (a < s.r) {
                    size_t id = base + a;
                    int n = std::min(64 - int(id & 63), s.r - a);
                    lake[id >> 6] |= (~uint64_t(0) >> (64 - n)) << (id & 63);
                    a += n;
                }
            }
        };

        for (int y = 2; y < gridSide - 2; ++y) {
            for (int x = 2; x < gridSide - 2; ++x) {
                uint16_t c = code(x, y);
                if (c > 2048 && code(x - 1, y) == c && code(x + 1, y) == c && code(x, y - 1) == c &&
                    code(x, y + 1) == c && code(x, y - 2) == c && code(x, y + 2) == c) {
                    grow(x, y);
                }
            }
        }
    }

    int binomialCell(int cx, int cy) const {
        static constexpr int k[5]{1, 4, 6, 4, 1};
        int sum = 0;
        for (int dy = -2; dy <= 2; ++dy) {
            int y = cy + dy;
            if (unsigned(y) >= unsigned(gridSide)) {
                continue;
            }
            int wy = k[dy + 2];
            for (int dx = -2; dx <= 2; ++dx) {
                int x = cx + dx;
                if (unsigned(x) >= unsigned(gridSide)) {
                    continue;
                }
                if (bit(lake, x, y)) {
                    sum += wy * k[dx + 2];
                }
            }
        }
        if (unsigned(cx) < unsigned(gridSide) && unsigned(cy) < unsigned(gridSide) &&
            bit(lake, cx, cy)) {
            sum -= 1;
        }
        return sum;
    }

    bool boxMayBeWet(double x0, double y0, double x1, double y1) const {
        int gx0 = std::max(0, int(std::floor(x0 / gridStep)) - 2);
        int gy0 = std::max(0, int(std::floor(y0 / gridStep)) - 2);
        int gx1 = std::min(gridSide - 1, int(std::ceil(x1 / gridStep)) + 2);
        int gy1 = std::min(gridSide - 1, int(std::ceil(y1 / gridStep)) + 2);
        for (int y = gy0; y <= gy1; ++y) {
            for (int x = gx0; x <= gx1; ++x) {
                // Sea / Oldevatnet threshold slightly above 0 m (2048 -> 0 m, 2050 -> +0.125 m).
                if (code(x, y) <= 2050 && x >= int(std::floor(x0 / gridStep)) &&
                    x <= int(std::ceil(x1 / gridStep)) && y >= int(std::floor(y0 / gridStep)) &&
                    y <= int(std::ceil(y1 / gridStep))) {
                    return true;
                }
                if (bit(lake, x, y)) {
                    return true;
                }
            }
        }
        return false;
    }

    bool isWet(double x, double y) const {
        double gx = std::clamp(x / gridStep, 0., double(gridSide - 1));
        double gy = std::clamp(y / gridStep, 0., double(gridSide - 1));
        int ix = std::min(int(gx), gridSide - 2);
        int iy = std::min(int(gy), gridSide - 2);
        double fx = gx - ix, fy = gy - iy;
        // Bilinear terrain elevation relative to sea level (code 2048 = 0 m).
        double c00 = altitude(code(ix, iy));
        double c10 = altitude(code(ix + 1, iy));
        double c01 = altitude(code(ix, iy + 1));
        double c11 = altitude(code(ix + 1, iy + 1));
        double elev = (c00 * (1. - fx) + c10 * fx) * (1. - fy) +
                      (c01 * (1. - fx) + c11 * fx) * fy;
        if (elev <= 0.05) {
            return true;
        }
        // Binomial 5x5 lake mask matching engine/lakes.cpp, trimmed slightly dry of 0.448.
        int b00 = binomialCell(ix, iy);
        int b10 = binomialCell(ix + 1, iy);
        int b01 = binomialCell(ix, iy + 1);
        int b11 = binomialCell(ix + 1, iy + 1);
        if ((b00 | b10 | b01 | b11) == 0) {
            return false;
        }
        double lm = ((b00 * (1. - fx) + b10 * fx) * (1. - fy) +
                     (b01 * (1. - fx) + b11 * fx) * fy) *
                    (1. / 255.);
        return lm > 0.42;
    }
};

uint32_t encodeCoord(double local) {
    long q = std::lround((local + 16.) * 32.);
    return uint32_t(std::clamp(q, 0L, 2047L));
}

// A short off-ground link has a round ground cap at either end. Keep a
// narrow unmarked core below each abutment for vegetation clearance. The
// wider original ribbon and its dashes resume under the raised approach.
void taper(const profile::Span &slab, unsigned cx, unsigned cy,
           std::vector<std::pair<uint32_t, uint32_t>> &segments) {
    constexpr unsigned coords = (1u << 22) - 1;
    auto unpack = [](uint32_t p) {
        return V3{(p & 2047) / 32. - 16., ((p >> 11) & 2047) / 32. - 16., 0.};
    };
    V3 origin{cx * 32. - .5 * regionWidth - slab.centre.x,
              cy * 32. - .5 * regionWidth - slab.centre.y, 0.};
    for (size_t i = 0, count = segments.size(); i < count; ++i) {
        auto [a, b] = segments[i];
        unsigned kind = (a >> 30) | ((b >> 29) & 4);
        if (kind != 4 && kind != 5) {
            continue;
        }
        V3 p = unpack(a), v = unpack(b) - p;
        double along = dot(v, slab.axis), len = length(v);
        double x = dot(origin + p, slab.axis), y = x + along;
        double inset = .5 * slab.metres + 2. + ((a >> 22) & 255) * .025;
        if (std::abs(along) < .8 * len || std::min(std::abs(x), std::abs(y)) >= inset) {
            continue;
        }
        V3 start = origin + p + v * (std::abs(x) < std::abs(y) ? 0. : 1.);
        double lateral = std::abs(dot(start, cross(zenith, slab.axis)));
        if (lateral > .5 * slab.width) {
            continue;
        }
        double under = slab.width - 1.1 - 2. * lateral;
        unsigned width = unsigned(std::max(1., std::floor(under * 20.)));
        unsigned core = (3u << 30) | (std::min(width, (a >> 22) & 255) << 22);
        if (std::max(std::abs(x), std::abs(y)) < inset) {
            segments[i] = {(a & coords) | core, b & coords};
            continue;
        }
        if (segments.size() == 255) {
            continue;
        }
        bool first = std::abs(x) < inset;
        double t = (std::copysign(inset, first ? y : x) - x) / along;
        V3 q = p + v * t;
        unsigned cut = encodeCoord(q.x) | (encodeCoord(q.y) << 11);
        if (cut == (a & coords) || cut == (b & coords)) {
            continue;
        }
        if (first) {
            double period = kind == 5 ? 12. : 6.;
            unsigned phase = ((b >> 22) + unsigned(std::lround(t * len * 128. / period))) & 127;
            segments[i] = {(a & ~coords) | cut, (b & ~(127u << 22)) | (phase << 22)};
            segments.emplace_back((a & coords) | core, cut);
        } else {
            segments[i].second = (b & ~coords) | cut;
            segments.emplace_back(cut | core, b & coords);
        }
    }
}

void emitClipped(const TileWater &water, unsigned cx, unsigned cy, uint32_t aWord, uint32_t bWord,
                 std::vector<std::pair<uint32_t, uint32_t>> &out, WaterClipStats &stats) {
    unsigned kind = (aWord >> 30) | ((bWord >> 29) & 4);
    if (kind >= 6) {
        out.emplace_back(aWord, bWord);
        ++stats.streamsKept;
        return;
    }
    double lax = (aWord & 2047) * (1. / 32.) - 16.;
    double lay = ((aWord >> 11) & 2047) * (1. / 32.) - 16.;
    double lbx = (bWord & 2047) * (1. / 32.) - 16.;
    double lby = ((bWord >> 11) & 2047) * (1. / 32.) - 16.;
    double ax = cx * 32. + lax, ay = cy * 32. + lay;
    double bx = cx * 32. + lbx, by = cy * 32. + lby;
    if (!water.boxMayBeWet(std::min(ax, bx), std::min(ay, by), std::max(ax, bx),
                           std::max(ay, by))) {
        out.emplace_back(aWord, bWord);
        return;
    }
    double dx = bx - ax, dy = by - ay;
    double len = std::hypot(dx, dy);
    int steps = std::clamp(int(std::ceil(len * 2.)), 4, 128);
    auto wetAt = [&](double t) { return water.isWet(ax + dx * t, ay + dy * t); };
    auto refine = [&](double dryT, double wetT) {
        for (int i = 0; i < 8; ++i) {
            double mid = .5 * (dryT + wetT);
            if (wetAt(mid)) {
                wetT = mid;
            } else {
                dryT = mid;
            }
        }
        return dryT;
    };

    double period = kind == 5 ? 12. : 6.;
    unsigned widthBits = aWord & (255u << 22);
    unsigned kindLow = aWord & (3u << 30);
    unsigned kindHigh = bWord & (1u << 31);
    unsigned paintBits = bWord & (3u << 29);
    double oldPhase = ((bWord >> 22) & 127u) * (period / 128.);

    auto pushSub = [&](double t0, double t1) {
        if (out.size() >= 255) {
            return;
        }
        double px = lax + (lbx - lax) * t0;
        double py = lay + (lby - lay) * t0;
        double qx = lax + (lbx - lax) * t1;
        double qy = lay + (lby - lay) * t1;
        uint32_t p = encodeCoord(px) | (encodeCoord(py) << 11);
        uint32_t q = encodeCoord(qx) | (encodeCoord(qy) << 11);
        if (p == q) {
            return;
        }
        unsigned arc = uint32_t(std::llround((oldPhase + t0 * len) * (128. / period))) & 127u;
        out.emplace_back(p | widthBits | kindLow, q | (arc << 22) | paintBits | kindHigh);
    };

    bool anyWet = false, anyDry = false;
    bool inDry = !wetAt(0.);
    double start = 0.;
    double prevT = 0.;
    bool prevWet = !inDry;
    anyWet |= prevWet;
    anyDry |= inDry;
    for (int i = 1; i <= steps; ++i) {
        double t = double(i) / double(steps);
        bool w = wetAt(t);
        anyWet |= w;
        anyDry |= !w;
        if (w != prevWet) {
            if (inDry) {
                double cut = refine(prevT, t);
                pushSub(start, cut);
                inDry = false;
            } else {
                start = refine(t, prevT);
                inDry = true;
            }
        }
        prevT = t;
        prevWet = w;
    }
    if (!anyWet) {
        out.emplace_back(aWord, bWord);
        return;
    }
    if (!anyDry) {
        ++stats.droppedSubmerged;
        return;
    }
    if (inDry) {
        pushSub(start, 1.);
    }
    ++stats.clippedSegments;
}
} // namespace

std::vector<uint32_t> clipSubmerged(std::span<const uint32_t> words, const Terrain &field,
                                    WaterClipStats *statsOut) {
    validate(words);
    WaterClipStats stats;
    TileWater water[2];
    if (field.width >= gridSide && field.height >= gridSide &&
        field.values.size() == size_t(field.width) * size_t(field.height)) {
        for (int ty = 0; ty < field.height / gridSide; ++ty) {
            for (int tx = 0; tx < field.width / gridSide; ++tx) {
                Region r = field.regions.at(tx, ty);
                if (r == Region::fjord || r == Region::olden) {
                    water[unsigned(r)].build(field, tx, ty);
                }
            }
        }
    }
    if (!water[0].present && !water[1].present) {
        if (statsOut) {
            *statsOut = stats;
        }
        return std::vector<uint32_t>(words.begin(), words.end());
    }

    // Build filtered page headers and dense segments first, then pack canonically.
    struct Cell {
        std::vector<std::pair<uint32_t, uint32_t>> segs;
    };
    struct Page {
        uint32_t rootIndex;
        uint32_t mask{};
        Cell cells[16];
    };
    std::vector<Page> pages;
    pages.reserve(12000);
    std::vector<std::pair<uint32_t, uint32_t>> cellSegs;
    cellSegs.reserve(64);
    for (uint32_t region = 0; region < 2; ++region) {
        for (uint32_t py = 0; py < rootSide; ++py) {
            for (uint32_t px = 0; px < rootSide; ++px) {
                uint32_t rootIdx = (region * rootSide + py) * rootSide + px;
                uint32_t entry = words[rootIdx];
                if (!entry) {
                    continue;
                }
                unsigned oldMask = entry >> 16;
                uint32_t oldPage = entry & 65535u;
                Page outPage{rootIdx};
                for (int slot = 0; slot < 16; ++slot) {
                    if (!((oldMask >> slot) & 1u)) {
                        continue;
                    }
                    uint32_t header = words[roots + oldPage * 16 + slot];
                    uint32_t count = header & 255u;
                    auto links = words.subspan((header >> 8) * 2, count * 2);
                    stats.inputSegments += count;
                    cellSegs.clear();
                    if (!water[region].present) {
                        for (uint32_t k = 0; k < count; ++k) {
                            cellSegs.emplace_back(links[2 * k], links[2 * k + 1]);
                        }
                    } else {
                        unsigned cx = px * 4 + (slot & 3);
                        unsigned cy = py * 4 + (slot >> 2);
                        for (uint32_t k = 0; k < count; ++k) {
                            emitClipped(water[region], cx, cy, links[2 * k], links[2 * k + 1],
                                        cellSegs, stats);
                        }
                        if (region == unsigned(Region::olden) && field.surveyPath.empty()) {
                            for (auto &slab : profile::crossings) {
                                // Endpoints may overhang the 32 m cells by up to 16 m.
                                double x = cx * 32. + 16. - .5 * regionWidth - slab.centre.x;
                                double y = cy * 32. + 16. - .5 * regionWidth - slab.centre.y;
                                if (std::max(std::abs(x), std::abs(y)) < 48.) {
                                    taper(slab, cx, cy, cellSegs);
                                }
                            }
                        }
                    }
                    if (!cellSegs.empty()) {
                        outPage.mask |= 1u << slot;
                        outPage.cells[slot].segs = cellSegs;
                        stats.outputSegments += cellSegs.size();
                    }
                }
                if (outPage.mask) {
                    pages.push_back(std::move(outPage));
                }
            }
        }
    }

    size_t totalSegPairs = 0;
    for (const auto &p : pages) {
        for (int s = 0; s < 16; ++s) {
            totalSegPairs += p.cells[s].segs.size();
        }
    }
    std::vector<uint32_t> out(roots + pages.size() * 16 + totalSegPairs * 2, 0);
    size_t cursor = roots + pages.size() * 16;
    for (size_t pi = 0; pi < pages.size(); ++pi) {
        const Page &p = pages[pi];
        out[p.rootIndex] = (p.mask << 16) | uint32_t(pi);
        size_t tile = roots + pi * 16;
        for (int slot = 0; slot < 16; ++slot) {
            const auto &segs = p.cells[slot].segs;
            if (segs.empty()) {
                continue;
            }
            out[tile + slot] = (uint32_t(cursor / 2) << 8) | uint32_t(segs.size());
            for (const auto &seg : segs) {
                out[cursor++] = seg.first;
                out[cursor++] = seg.second;
            }
        }
    }
    validate(out);
    if (statsOut) {
        *statsOut = stats;
    }
    return out;
}
} // namespace lanes

void loadLanes(const Gpu &gpu, Buffer &table, const Terrain &field, const char *path) {
    if (!field.surveyPath.empty()) {
        // Standalone surveys reuse the fjord climate. Give the shader a full
        // empty root so that none of the packaged island geometry can leak.
        std::vector<uint32_t> empty(lanes::roots);
        table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, empty.data(),
                     empty.size() * sizeof(uint32_t));
        return;
    }
    for (int j = 0; j < field.height / gridSide; ++j) {
        for (int i = 0; i < field.width / gridSide; ++i) {
            if (field.regions.at(i, j) <= Region::olden) {
                auto words = lanes::clipSubmerged(lanes::read(path), field);
                table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, words.data(),
                             words.size() * sizeof(uint32_t));
                return;
            }
        }
    }
    // No Norwegian islands in the atlas. Keep a valid descriptor.
    constexpr uint64_t zero = 0;
    table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &zero, sizeof zero);
}
} // namespace fly
