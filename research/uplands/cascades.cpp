// Bake steep streams, in metres relative to each 10 m terrain grid.
// Adapted from © Kartverket CC BY 4.0, see assets/SOURCES.md.
#include "heights.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <zstd.h>

namespace {
using namespace fly;
constexpr int offsets[] = {-gridSide, -1, 1, gridSide, -gridSide - 1, -gridSide + 1,
                           gridSide - 1, gridSide + 1};
constexpr int minArea = 4000; // 0.4 km² contributing area
constexpr int side = 512, tile = 160, margin = 21;
using Texel = std::array<uint8_t, 4>;
std::array<Texel, side * side> atlas;
constexpr int cells = 6;
constexpr int pageWords = cells * cells + 8; // segment masks and 256 crown exclusion bits
int cursor = 0, pageCount = 0;

// Priority flood. Bucket queues exploit the bounded 16 bit heights. Keep the
// first spill path on flats, otherwise drain to the steepest of eight neighbours.
struct Watershed {
    Heights height;
    std::vector<int> out, area, upstream;
    explicit Watershed(const char *file)
        : height(loadHeights(file)), out(gridArea, -1), area(gridArea, 1),
          upstream(gridArea, -1) {
        auto z = height;
        std::vector<int> order;
        order.reserve(gridArea);
        std::vector<std::vector<int>> buckets(65536);
        for (int i = 0; i < gridArea; i++) {
            if (altitude(z[i]) <= 0.) {
                out[i] = i;
            }
        }
        // The packaged islands have a submerged border. Start at the coast.
        for (int i = 0; i < gridArea; ++i) {
            if (out[i] >= 0) {
                continue;
            }
            if (i < gridSide || i + gridSide >= gridArea || i % gridSide == 0 ||
                i % gridSide == gridSide - 1) {
                throw std::runtime_error("Expected submerged island border");
            }
            for (int d : offsets) {
                if (altitude(z[i + d]) <= 0.) {
                    out[i] = i + d;
                    buckets[z[i]].push_back(i);
                    break;
                }
            }
        }
        for (auto &queue : buckets) {
            for (size_t j = 0; j < queue.size(); ++j) {
                int i = queue[j];
                order.push_back(i);
                int best = 0;
                for (int k = 0; k < 8; ++k) {
                    int next = i + offsets[k];
                    if (out[next] < 0) {
                        out[next] = i;
                        z[next] = std::max(z[next], z[i]);
                        buckets[z[next]].push_back(next);
                    }
                    int grade = (z[i] - z[next]) * (k < 4 ? 1414 : 1000);
                    if (grade > best) {
                        best = grade;
                        out[i] = next;
                    }
                }
            }
        }
        for (auto j = order.rbegin(); j != order.rend(); ++j) {
            int from = *j, to = out[from];
            area[to] += area[from];
            if (upstream[to] < 0 || area[from] > area[upstream[to]]) {
                upstream[to] = from;
            }
        }
    }
};

struct Point {
    double x, y, z, width;
};

struct Segment {
    Point a, b;
};

Point centre(int i, const Watershed &w) {
    // Smooth only in the longitudinal direction. At each junction the
    // main stem owns the upstream tangent and the tributary joins it.
    int a = w.upstream[i], b = w.out[i];
    int aa = a < 0 ? -1 : w.upstream[a], bb = w.out[b];
    int ids[] = {aa, a, i, b, bb};
    int weights[] = {1, 4, 6, 4, 1};
    Point p{};
    for (int k = 0; k < 5; ++k) {
        int j = ids[k] < 0 ? i : ids[k];
        double weight = weights[k] / 16.;
        p.x += weight * (j % gridSide) * gridStep;
        p.y += weight * (j / gridSide) * gridStep;
        p.z += weight * std::max(0., altitude(w.height[j]));
    }
    // A sublinear hydraulic width proxy, in metres from the centreline.
    double km2 = w.area[i] * .0001;
    p.width = std::min(5., .83 + 1.24 * std::sqrt(km2));
    return p;
}

using Pages = std::vector<std::vector<Segment>>;

void scatter(Pages &pages, Segment s) {
    int x0 = int(std::min(s.a.x, s.b.x) - margin) / tile;
    int x1 = int(std::max(s.a.x, s.b.x) + margin) / tile;
    int y0 = int(std::min(s.a.y, s.b.y) - margin) / tile;
    int y1 = int(std::max(s.a.y, s.b.y) + margin) / tile;
    for (int y = std::max(y0, 0); y <= std::min(y1, 255); ++y) {
        for (int x = std::max(x0, 0); x <= std::min(x1, 255); ++x) {
            pages[y * 256 + x].push_back(s);
        }
    }
}

Texel pack(const Point &p, int x, int y) {
    int dx = std::lround(p.x) - x * tile + 48;
    int dy = std::lround(p.y) - y * tile + 48;
    int z = std::lround(p.z);
    int w = std::lround(6. * p.width);
    if (dx < 0 || dy < 0 || dx > 255 || dy > 255 || z < 0 || z > 2047 || w < 0 || w > 31) {
        throw std::runtime_error("Segment out of range");
    }
    return {uint8_t(dx), uint8_t(dy), uint8_t(z), uint8_t((z >> 8) | (w << 3))};
}

void bake(const char *file, int region) {
    Watershed w(file);
    Pages pages(256 * 256);
    int count = 0;
    for (int i = 0; i < gridArea; ++i) {
        if (w.area[i] < minArea || w.out[i] == i) {
            continue;
        }
        // Follow each stem from its first qualifying cell to a confluence,
        // collecting the steep portions even if they cross a short ledge.
        if (w.upstream[i] >= 0 && w.area[w.upstream[i]] >= minArea) {
            continue;
        }
        std::vector<Point> path;
        int j = i;
        do {
            path.push_back(centre(j, w));
            int next = w.out[j];
            if (w.out[next] == next || w.upstream[next] != j) {
                path.push_back(centre(next, w));
                break;
            }
            j = next;
        } while (true);
        int n = int(path.size()) - 1;
        for (int k = 0; k < n; k += 2) {
            int a = std::max(0, k - 4), b = std::min(n, k + 6);
            double drop = path[a].z - path[b].z;
            if (drop < std::max(36., 7. * (b - a)) || path[k].z > 1640.) {
                continue;
            }
            Point from = path[k], to = path[std::min(n, k + 2)];
            if (from.z <= to.z) {
                continue;
            }
            scatter(pages, {from, to});
            ++count;
        }
    }
    int used = 0, peak = 0, exclusions = 0;
    for (int i = 0; i < 256 * 256; ++i) {
        auto &list = pages[i];
        if (list.empty()) {
            continue;
        }
        ++used;
        int x = i % 256, y = i / 256;
        peak = std::max(peak, int(list.size()));
        // A 6x6 bitmask index keeps the innermost search local. Each
        // search tests only segments whose padded bounds overlap its cell.
        int masks = side * 256 + pageCount * pageWords;
        if (list.size() > 32 || masks + pageWords + 2 * (cursor + list.size()) > atlas.size()) {
            throw std::runtime_error("Atlas full");
        }
        int page = ++pageCount; // reserve zero for an empty page
        atlas[y * side + region * 256 + x] = {uint8_t(cursor), uint8_t(cursor >> 8),
                                               uint8_t(page), uint8_t(page >> 8)};
        int bit = 0;
        for (const auto &s : list) {
            int pixel = side * side - 2 * ++cursor;
            auto a = atlas[pixel] = pack(s.a, x, y);
            auto b = atlas[pixel + 1] = pack(s.b, x, y);
            for (int j = 0; j < cells * cells; ++j) {
                double left = (j % cells) * double(tile) / cells + 48.;
                double bottom = (j / cells) * double(tile) / cells + 48.;
                double pad = margin + double(tile) / cells;
                if (left > std::max(a[0], b[0]) + margin ||
                    bottom > std::max(a[1], b[1]) + margin ||
                    left + pad < std::min(a[0], b[0]) ||
                    bottom + pad < std::min(a[1], b[1])) {
                    continue;
                }
                atlas[masks + j][bit / 8] |= uint8_t(1u << (bit % 8));
            }
            // The vegetation field and the procedural forest use the
            // same 10 m cells. Clear roots only in cells touched by the
            // wetted track. Preserve the measured Olden canopy footprint.
            double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y;
            for (int j = 0; j < 256; ++j) {
                double east = x * tile + (j % 16) * gridStep + 5.;
                double north = y * tile + (j / 16) * gridStep + 5.;
                if (region == 1 && east + 5. >= 23280. && east - 5. < 27376. &&
                    north + 5. >= 21480. && north - 5. < 25576.) {
                    continue;
                }
                double u = east - s.a.x, v = north - s.a.y;
                double t = std::clamp((u * dx + v * dy) / std::max(.01, dx * dx + dy * dy),
                                      0., 1.);
                double width = s.a.width + t * (s.b.width - s.a.width);
                // Half-diagonal covers roots at the far corner of a cell.
                if (std::hypot(u - t * dx, v - t * dy) <= width + 7.08) {
                    auto &bits = atlas[masks + cells * cells + j / 32][(j / 8) % 4];
                    auto flag = uint8_t(1u << (j % 8));
                    exclusions += !(bits & flag);
                    bits |= flag;
                }
            }
            ++bit;
        }
    }
    std::printf("%s: %d segments, %d pages, %d peak, %d cumulative slots, %d wet cells\n",
                file, count, used, peak, cursor, exclusions);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("cascades output.zst");
    }
    bake("assets/fjord.efh", 0);
    bake("assets/olden.efh", 1);
    std::vector<char> packed(ZSTD_compressBound(sizeof atlas));
    size_t n = ZSTD_compress(packed.data(), packed.size(), atlas.data(), sizeof atlas, 15);
    if (ZSTD_isError(n)) {
        throw std::runtime_error(ZSTD_getErrorName(n));
    }
    std::ofstream file(argv[1], std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(packed.data(), n);
    file.close();
    std::printf("%zu bytes\n", n);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
