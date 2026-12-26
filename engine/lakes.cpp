#include "resident_runs.hpp"
#include "resident_pages.hpp"
#include <array>
#include <bit>
#include <limits>
#include <stdexcept>
#ifdef __SSE2__
#include <immintrin.h>
#endif

namespace fly::resident {
namespace {
// The dry-season Sossusvlei survey contains flat clay pans. The canyon
// survey has only the main river, already modelled by the sea-level
// surface. Neither survey has evidence of elevated standing water.
bool mayContainLakes(Region region) {
    return region != Region::dunes && region != Region::canyon && region != Region::sea;
}

// Four-neighbour growth is relative to the original seed, including over
// quantisation boundaries. A rejected component still owns its visited cells.
struct Flood {
    const Terrain &field;
    std::vector<Run> &runs;
    std::vector<Lake> &bodies;
    std::vector<uint64_t> seen;
    const uint16_t *v = field.values.data();
    int w = field.width, h = field.height;

    bool marked(int id) const { return (seen[id >> 6] >> (id & 63)) & 1; }

    void mark(int left, int end) {
        while (left < end) {
            int n = std::min(64 - (left & 63), end - left);
            seen[left >> 6] |= (~uint64_t(0) >> (64 - n)) << (left & 63);
            left += n;
        }
    }

    // A one-dimensional terrace can seed a flood on gently sloping land.
    // Require one level 3x3 neighbourhood anywhere in the candidate. Keep
    // the original growth order so adjacent basins retain the same cells.
    bool levelCore(size_t first) const {
        for (size_t i = first; i < runs.size(); ++i) {
            auto [row, left, right] = runs[i];
            if (!row || row + 1 == h) {
                continue;
            }
            for (int k = std::max(1, left); k < std::min(w - 1, right); ++k) {
                const uint16_t *p = v + row * w + k;
                if (*p == p[-1] && *p == p[1] && *p == p[-w] && *p == p[w] &&
                    *p == p[-w - 1] && *p == p[-w + 1] && *p == p[w - 1] && *p == p[w + 1]) {
                    return true;
                }
            }
        }
        return false;
    }

    void grow(int x, int y) {
        const int seed = y * w + x;
        if (marked(seed)) {
            return;
        }
        const int code = v[seed];
        int cells = 0, x0 = x, x1 = x, y0 = y, y1 = y;
        auto free = [&](int i) { return unsigned(v[i] - code + 3) <= 6 && !marked(i); };
        // Expand each unvisited intersection into its maximal free run.
        auto expand = [&](int row, int a, int end) {
            const int base = row * w;
            while (a < end) {
                if (!free(base + a)) {
                    ++a;
                    continue;
                }
                int left = a;
                while (left > 0 && free(base + left - 1)) {
                    --left;
                }
                ++a;
                while (a < w && free(base + a)) {
                    ++a;
                }
                mark(base + left, base + a);
                cells += a - left;
                x0 = std::min(x0, left);
                x1 = std::max(x1, a - 1);
                y0 = std::min(y0, row);
                y1 = std::max(y1, row);
                runs.push_back({row, left, a});
            }
        };
        size_t first = runs.size();
        expand(y, x, x + 1);
        for (size_t i = first; i < runs.size(); ++i) {
            Run r = runs[i];
            if (r.y) {
                expand(r.y - 1, r.left, r.right);
            }
            if (r.y + 1 < h) {
                expand(r.y + 1, r.left, r.right);
            }
        }
        if (cells < 256 || x1 - x0 < 5 || y1 - y0 < 5 || !levelCore(first)) {
            runs.resize(first);
            return;
        }
        bodies.push_back({field.origin + V3{(x0 + x1) * gridStep * .5, (y0 + y1) * gridStep * .5,
                                            altitude(code)},
                          {(x1 - x0 + 1) * gridStep * .5, (y1 - y0 + 1) * gridStep * .5, 0},
                          cells});
    }
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
    // The survey width is a multiple of 32. Horizontal neighbours of
    // the outer lanes fall in the preceding/following (valid) row and
    // those lanes are excluded from the final mask.
    __attribute__((target("avx512bw"))) void wideScan() {
        for (int y = 2; y < h - 2; ++y) {
            for (int first = 0; first < w; first += gridSide) {
                if (!mayContainLakes(field.regions.at(first / gridSide, y / gridSide))) {
                    continue;
                }
                const int end = std::min(w, first + gridSide);
                for (int x = first; x < end; x += 32) {
                    int id = y * w + x;
                    const auto *p = v + id;
                    auto c = _mm512_loadu_si512(p);
                    unsigned mask = _mm512_cmpgt_epu16_mask(c, _mm512_set1_epi16(2048));
                    if (!mask) {
                        continue;
                    }
                    mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p - 1));
                    mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + 1));
                    if (!mask) {
                        continue;
                    }
                    mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p - w));
                    mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + w));
                    mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p - 2 * w));
                    mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + 2 * w));
                    if (!mask) {
                        continue;
                    }
                    if (x == 0) {
                        mask &= ~3u;
                    }
                    if (x == w - 32) {
                        mask &= ~(3u << 30);
                    }
                    mask &= ~unsigned(seen[id >> 6] >> (id & 63));
                    while (mask) {
                        grow(x + std::countr_zero(mask), y);
                        mask &= mask - 1;
                    }
                }
            }
        }
    }
#endif
    void scan() {
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
        if (w % 32 == 0 && __builtin_cpu_supports("avx512bw")) {
            wideScan();
            return;
        }
#endif
        for (int y = 2; y < h - 2; ++y) {
            const auto *p = v + y * w;
            int x = 2;
#ifdef __SSE2__
            for (; x + 8 <= w - 2; x += 8) {
                auto load = [&](int i) {
                    return _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + x + i));
                };
                auto c = load(0);
                auto eq = [&](int i) { return _mm_cmpeq_epi16(c, load(i)); };
                auto pair = [&](int d) { return _mm_and_si128(eq(-d), eq(d)); };
                auto sea =
                    _mm_cmpeq_epi16(_mm_subs_epu16(c, _mm_set1_epi16(2048)), _mm_setzero_si128());
                auto flat = _mm_and_si128(_mm_and_si128(pair(1), pair(w)), pair(2 * w));
                unsigned mask = _mm_movemask_epi8(_mm_andnot_si128(sea, flat)) & 0x5555;
                while (mask) {
                    grow(x + std::countr_zero(mask) / 2, y);
                    mask &= mask - 1;
                }
            }
#endif
            for (; x < w - 2; ++x) {
                int c = p[x];
                if (c > 2048 && p[x - 1] == c && p[x + 1] == c && p[x - w] == c && p[x + w] == c &&
                    p[x - 2 * w] == c && p[x + 2 * w] == c) {
                    grow(x, y);
                }
            }
        }
    }
};
} // namespace

void Runs::find(const Terrain &field, std::vector<Lake> &bodies) {
    spans.clear();
    bodies.clear();
    if (field.width < 0 || field.height < 0 ||
        size_t(field.width) * field.height != field.values.size() ||
        field.values.size() > std::numeric_limits<int>::max()) {
        throw std::invalid_argument("Invalid lake grid");
    }
    if (field.width < 6 || field.height < 6) {
        return;
    }
    if (field.width <= gridSide && field.height <= gridSide &&
        !mayContainLakes(field.regions.at(0, 0))) {
        return;
    }
    Flood flood{field, spans, bodies};
    flood.seen = zeroGrid<uint64_t>((field.values.size() + 63) / 64);
    // Exclude dry tiles from both seeding and cross-tile growth. Keep
    // the per-cell inner loops free of region and boundary lookups.
    for (int y = 0; y < field.height; y += gridSide) {
        for (int x = 0; x < field.width; x += gridSide) {
            if (!mayContainLakes(field.regions.at(x / gridSide, y / gridSide))) {
                for (int row = y; row < std::min(field.height, y + gridSide); ++row) {
                    int base = row * field.width;
                    flood.mark(base + x, base + std::min(field.width, x + gridSide));
                }
            }
        }
    }
    flood.scan();
}

void addRun(uint8_t *row, int width, int left, int right, int dy) {
    // A solid run contributes 16 horizontally in its interior. At the ends,
    // take the exact difference between two clipped binomial prefix sums.
    constexpr int k[] = {1, 4, 6, 4, 1};
    constexpr int prefix[] = {0, 1, 5, 11, 15, 16};
    const int weight = k[dy + 2];
    auto edge = [&](int x) {
        int lo = std::clamp(x - right + 3, 0, 5);
        int hi = std::clamp(x - left + 3, 0, 5);
        row[x] += weight * (prefix[hi] - prefix[lo]) - (dy == 0 && x >= left && x < right);
    };
    int x = std::max(0, left - 2);
    int end = std::min(width, right + 2);
    for (; x < std::min(left + 2, end); ++x) {
        edge(x);
    }
    for (; x < right - 2; ++x) {
        row[x] += 16 * weight - (dy == 0);
    }
    for (; x < end; ++x) {
        edge(x);
    }
}

void Runs::mask(int width, int height, std::vector<uint8_t> &water) const {
    water.assign(size_t(width) * height, 0);
    for (auto [y, left, right] : spans) {
        for (int j = std::max(-2, -y); j <= std::min(2, height - 1 - y); ++j) {
            addRun(water.data() + (y + j) * width, width, left, right, j);
        }
    }
}
} // namespace fly::resident

namespace fly {
void Lakes::find(const Terrain &field) {
    resident::Runs runs;
    runs.find(field, bodies);
    runs.mask(field.width, field.height, water);
}

Plane mirrorView(std::span<const Lake> lakes, const Camera &camera, double aspect) {
    // Select a single planar reflection. Other water surfaces retain the sky.
    // Keep ownership independent of flight history and renderer cadence.
    struct Peer {
        double height, score;
    };

    // Measure the ocean priority relative to a square with the viewport's
    // height in focal-length units. A wider lens shows more competing water.
    // Broaden the selection window independently of the rendered lens.
    // At high magnification an exact clip can change the selected lake
    // within one simulation tick, while a centre-only score includes
    // off-axis lakes.
    constexpr double width = .25;
    const double scale = 2. * std::tan(.5 * camera.verticalFov);
    const double span2 = scale * scale + width * width;
    const double sea = .033 * span2;
    const double yExtent = .5 * std::sqrt(span2);
    const double xExtent = .5 * std::sqrt(scale * scale * aspect * aspect + width * width);
    const V3 horizontal = camera.axes.forward * xExtent;
    const V3 vertical = camera.axes.forward * yExtent;
    const double normX = 1. / std::sqrt(1. + xExtent * xExtent);
    const double normY = 1. / std::sqrt(1. + yExtent * yExtent);
    const std::array<V3, 4> inward{
        (horizontal + camera.axes.right) * normX, (horizontal - camera.axes.right) * normX,
        (vertical + camera.axes.up) * normY, (vertical - camera.axes.up) * normY};
    const double cutoff = 2. / sea;
    const double range = cutoff / .18;
    auto smooth = [](double t) {
        t = std::clamp(t, 0., 1.);
        return t * t * (3. - 2. * t);
    };
    auto project = [&](const Lake &lake, V3 d, double area, double centre2) -> Peer {
        const double x = std::max(0., std::abs(d.x) - lake.half.x);
        const double y = std::max(0., std::abs(d.y) - lake.half.y);
        const double xy = x * x + y * y, distance2 = xy + d.z * d.z;
        const double divisor = distance2 + .18 * centre2 + 25.;
        if (divisor > area * cutoff) {
            return {};
        }
        const V3 f = camera.axes.forward;
        const double centre = dot(d, f);
        double front = centre;
        if (xy < area) {
            // A long lake's centre can be behind a pilot flying over it.
            V3 nearest{std::copysign(x, d.x), std::copysign(y, d.y), d.z};
            front += std::max(0., dot(nearest, f) - centre) * smooth(1. - xy / area);
        }
        const double visible = std::clamp(.65 + front / std::max(20., std::sqrt(area)), 0., 1.);
        const double incline =
            -d.z / std::sqrt(std::max(distance2, camera.nearPlane * camera.nearPlane));
        // Blend from full support over a lake to a cosine-squared angular
        // falloff for distant bodies. Near the shoreline the centre direction
        // can point outside the camera even when the lake fills its view.
        const double axis = std::max(0., centre);
        const double reach = std::max(centre2, camera.nearPlane * camera.nearPlane);
        const double mass = (area * reach + distance2 * axis * axis) / (area + distance2);
        double score = visible * incline * area * mass / (divisor * reach);
        if (score <= .5 * sea) {
            return {};
        }
        // Signed support of the horizontal bounds against the view cone.
        // Sum the squared positive excesses across all four side planes so
        // both the score and its gradient stay continuous across frustum
        // corners during banking, panning and zooming.
        double gap2 = 0.;
        for (auto normal : inward) {
            double radius = std::abs(normal.x) * lake.half.x + std::abs(normal.y) * lake.half.y;
            double outside = std::max(0., -dot(normal, d) - radius);
            gap2 += outside * outside;
        }
        double variance = width * width * reach;
        double response = variance / (variance + gap2);
        return {lake.centre.z, score * response * response};
    };

    Peer best{};
    // Keep spare room for clusters of competitive lakes during a zoom.
    std::array<Peer, 16> shortlist;
    size_t count = 0;
    for (const auto &lake : lakes) {
        V3 d = lake.centre - camera.eye;
        if (d.z >= 0.) {
            continue;
        }
        // Scores below half the ocean priority cannot contribute. Reject
        // distant bodies from the centre term alone before reading extents.
        const double area = gridStep * gridStep * lake.cells;
        const double centre2 = norm2(d);
        if (centre2 > area * range) {
            continue;
        }
        Peer site = project(lake, d, area, centre2);
        if (site.score <= .5 * std::max(sea, best.score)) {
            continue;
        }
        if (count < shortlist.size()) {
            shortlist[count] = site;
        }
        ++count;
        if (site.score > best.score || (site.score == best.score && site.height < best.height)) {
            best = site;
        }
    }
    if (best.score <= sea) {
        return {0., smooth(2. * (sea - best.score) / sea)};
    }
    if (count == 1) {
        return {best.height, smooth(2. * (best.score - sea) / best.score)};
    }

    // Arbitrary body counts remain valid. No truncation or heap fallback.
    const bool stored = count <= shortlist.size();
    const auto n = stored ? count : lakes.size();
    auto at = [&](size_t k) {
        if (stored) {
            return shortlist[k];
        }
        const auto &lake = lakes[k];
        V3 d = lake.centre - camera.eye;
        if (d.z >= 0.) {
            return Peer{};
        }
        return project(lake, d, gridStep * gridStep * lake.cells, norm2(d));
    };
    auto strength = [&](double score) { return smooth(2. * score / best.score - 1.); };

    // Compare each pair symmetrically. Identical levels reinforce one
    // reflection. Opposing levels attenuate it through a tie. Fractional
    // agreement follows the shader's narrow-footprint compatibility range.
    double rival = sea, offset = 0., total = 0.;
    for (size_t i = 0; i < n; ++i) {
        auto a = at(i);
        if (a.score <= .5 * best.score) {
            continue;
        }
        double suppression = 0.;
        for (size_t j = 0; j < n; ++j) {
            if (j == i) {
                continue;
            }
            auto b = at(j);
            if (b.score <= .5 * best.score) {
                continue;
            }
            double separate = smooth((std::abs(a.height - b.height) - .75) / (4. - .75));
            rival = std::max(rival, std::min(a.score, b.score) * separate);
            suppression = std::max(suppression, strength(b.score) * separate);
        }
        double weight = strength(a.score) * (1. - suppression);
        offset += weight * (a.height - best.height);
        total += weight;
    }
    return {best.height + (total > 0. ? offset / total : 0.),
            smooth(2. * (best.score - rival) / best.score)};
}
} // namespace fly
