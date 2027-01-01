#include "crowns-format.hpp"
#include "lanes.hpp"
#include "read_pack.hpp"
#include "survey.hpp"
#include "villages_clearance.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace fly {
namespace {
constexpr unsigned side = 2564, tileSize = side * side;

// The 10 m fractional cover, NDVI and brightness codes determine a
// stand's mean optical residual. Weight both estimates by cover so bare
// ground, rock or grass between isolated trees contributes less. The
// generated cells and measured stems share the same 1/16 m coordinates.
inline uint32_t leafOptics(uint16_t cell) {
    static constexpr auto table = [] {
        std::array<uint32_t, 4096> codes{};
        for (int i = 0; i < 4096; ++i) {
            double cover = i >> 8, index = (i >> 4) & 15, value = i & 15;
            double relative = std::clamp(.4 * value * value / (225. * .03), .36, 1.88);
            double mass = .64 * (cover / 15.) * (relative - 1.);
            // Log green/red from Sentinel-2 B03 and B04. Centre the
            // estimate on the Järvselja stand mean, log(.0322/.0181).
            double pigment = (.177 * (index - 13.) + .059 * (value - 4.) -
                              .006 * (cover - 12.) - .016) * (cover / 15.);
            unsigned luma = std::clamp(int(6.5 + 16. * mass), 0, 15);
            unsigned hue = std::clamp(int(1.5 + 8. * pigment), 0, 3);
            codes[i] = (luma << 16) | (hue << 2);
        }
        return codes;
    }();
    return table[(cell & 255) | ((cell >> 4) & 0xf00)];
}

// Groups of measured crowns at 1/16 m offsets from a 10 m cell corner.
// Each of four altitude bands and 16 fractional covers has 64 groups.
struct Record {
    uint8_t x, y, height, radius;
};

struct Library {
    static constexpr unsigned groups = 4 * 16 * 64;
    static constexpr unsigned limit = 17;
    std::array<uint16_t, groups + 1> begin;

    struct Input {
        std::array<uint16_t, groups + 1> offsets;
        std::array<Record, UINT16_MAX> samples;
    };

    struct Border {
        static constexpr unsigned active = (1u << limit) - 1;
        static constexpr unsigned open = (8u << 24) | (8u << 28);
        uint32_t east{open}, north{open};

        // Bits 24..31 store the available displacement in either direction
        // after permuting the two adjacent 1/16 m offsets of each pair.
        static void bound(uint32_t &mask, uint8_t pos, unsigned index) {
            unsigned lo = std::min((mask >> 24) & 15u, unsigned(pos & ~1));
            unsigned hi = std::min(mask >> 28, unsigned((159 - pos) & ~1));
            mask = (mask & active) | (lo << 24) | (hi << 28);
            if (pos >= 128) {
                mask |= 1u << index;
            }
        }

        static int shift(uint32_t axis, uint32_t seed) {
            int d = int((seed & 255) * 17 / 256) - 8;
            // Keep each candidate group inside its original 10 m cell.
            unsigned lo = (axis >> 24) & 15u, hi = axis >> 28;
            return unsigned(d) + lo <= lo + hi ? d : 0;
        }
    };

    std::vector<Record> oriented;
    unsigned stride;
    std::array<std::array<Border, groups>, 8> masks;
    std::vector<uint8_t> species = readPack("assets/species.zst", 2 * tileSize / 4, true);

    Library() {
        static_assert(offsetof(Input, samples) == sizeof begin && sizeof(Record) == 4);
        auto close = [](FILE *f) { std::fclose(f); };
        std::unique_ptr<FILE, decltype(close)> file(std::fopen("assets/stands.efp", "rb"), close);
        auto data = std::make_unique_for_overwrite<Input>();
        auto &samples = data->samples;
        crown_file::Header h;
        if (!file || std::fread(&h, sizeof h, 1, file.get()) != 1 || h.magic != 0x31504645 ||
            !h.count || h.count > samples.size()) {
            throw std::runtime_error("Missing or invalid forest templates assets/stands.efp");
        }
        size_t bytes = sizeof begin + sizeof(Record) * h.count;
        if (std::fread(data.get(), 1, bytes, file.get()) != bytes ||
            std::fgetc(file.get()) != EOF ||
            crown_file::crc32c(std::as_bytes(std::span{data.get(), 1}).first(bytes)) !=
                h.checksum) {
            throw std::runtime_error("Corrupt forest templates");
        }
        begin = data->offsets;
        if (begin[0] || begin[groups] != h.count) {
            throw std::runtime_error("Corrupt forest templates");
        }
        for (unsigned i = 0; i < groups; ++i) {
            if (unsigned(begin[i + 1] - begin[i]) > limit) {
                throw std::runtime_error("Bad forest template index");
            }
        }
        for (unsigned i = 0; i < h.count; ++i) {
            auto c = samples[i];
            if (c.x >= 160 || c.y >= 160 || c.height < 21 || c.height > 240 || !c.radius) {
                throw std::runtime_error("Bad forest template row");
            }
        }

        // The earlier cell wins an edge conflict. Match the measured marginal
        // density by contracting the receiving edge in the proposal distribution.
        auto permit = [](int v) {
            float x = v + .5f;
            float correction = x < 24 ? x * .225f * (1.f - x / 48.f) : (160.f - x) * 2.7f / 136.f;
            return uint8_t(x - correction);
        };
        stride = h.count;
        oriented.resize(8 * stride);
        for (unsigned t = 0; t < 8; ++t) {
            for (unsigned k = 0; k < groups; ++k) {
                for (unsigned i = begin[k]; i < begin[k + 1]; ++i) {
                    auto c = samples[i];
                    if (t & 1) {
                        std::swap(c.x, c.y);
                    }
                    c.x = permit(t & 2 ? 159 - c.x : c.x);
                    c.y = permit(t & 4 ? 159 - c.y : c.y);
                    oriented[t * stride + i] = c;
                    Border::bound(masks[t][k].east, c.x, i - begin[k]);
                    Border::bound(masks[t][k].north, c.y, i - begin[k]);
                }
            }
        }
    }
};

inline uint32_t mix(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    return v ^ (v >> 16);
}

struct Cell {
    const Record *samples;
    uint32_t east, north, shift, variation;

    void vary(const Library::Border &mask, uint32_t random) {
        east = mask.east & Library::Border::active;
        north = mask.north & Library::Border::active;
        int x = Library::Border::shift(mask.east, random >> 8);
        int y = Library::Border::shift(mask.north, random >> 16);
        shift = uint32_t(x + y * 256);
        variation = mix(random ^ 0x2d3a82b5u);
    }

    Record point(unsigned i) const {
        // Admissible shifts keep both coordinates in [0,159], so a single
        // modular add handles both axes without carrying into the marks.
        uint32_t p = std::bit_cast<uint32_t>(samples[i]);
        // A two-bit permutation anchored at the minimum H code preserves
        // all 220 valid heights. Radius codes below four stay unmodified.
        constexpr uint32_t origin = 21u << 16;
        uint32_t mask = p < 0x04000000u ? 0x00030101u : 0x03030101u;
        uint32_t changes = std::rotr(variation, int(i)) & mask;
        return std::bit_cast<Record>(((p - origin) ^ changes) + shift + origin);
    }

    bool near(int x, int y, uint32_t bits) const {
        while (bits) {
            auto p = point(std::countr_zero(bits));
            int dx = x - p.x, dy = y - p.y;
            if (dx * dx + dy * dy < 24 * 24) {
                return true;
            }
            bits &= bits - 1;
        }
        return false;
    }

    bool west(int s, int t) const { return near(s + 160, t, east); }

    bool south(int s, int t) const { return near(s, t + 160, north); }
};

// A 32-bit hash supplies four approximately independent bytes. Interpolate
// their centred sum on a 40 m grid. Normalize the changing variance before
// mapping it through a smooth approximation to the normal CDF.
struct Stand {
    int samples[6][6];
    int i, j;

    void prepare(int x, int y, unsigned island) {
        i = x >> 2;
        j = y >> 2;
        unsigned origin = i + j * 2048 + island * (1u << 22);
        for (int b = 0; b < 6; ++b) {
            for (int a = 0; a < 6; ++a) {
                uint32_t v = mix((origin + a + b * 2048) ^ 0xd541638bu);
                samples[b][a] =
                    int((v & 255) + ((v >> 8) & 255) + ((v >> 16) & 255) + (v >> 24)) - 510;
            }
        }
    }

    unsigned rank(int x, int y, uint32_t random, float residual) const {
        int u = x & 3, v = y & 3;
        int a = (x >> 2) - i, b = (y >> 2) - j;
        auto row = [&](int k) { return (4 - u) * samples[k][a] + u * samples[k][a + 1]; };
        int z = (4 - v) * row(b) + v * row(b + 1) + (int(random >> 24) - 128) * 4;
        constexpr float scale[] = {.25f, .31622777f, .35355339f, .31622777f};
        float t = std::clamp(
            .5f + float(z) * scale[u] * scale[v] * (.230f / 147.8f) + residual * .022f, 0.f, 1.f);
        return unsigned(t * t * (3 - 2 * t) * 63.999f);
    }
};

const Library &library() {
    static const Library lib;
    return lib;
}

// All products use integer distances to the four adjacent terrain nodes.
// There are 320 half-bins per 10 m terrain cell along each axis.
struct Elevations {
    int a, b, c, d;

    uint64_t sample(int u, int v) const {
        int lo = a * 320 + (b - a) * u, hi = c * 320 + (d - c) * u;
        return uint64_t(lo) * (320 - v) + uint64_t(hi) * v;
    }

    uint64_t interpolate(int s, int t) const { return sample(2 * s + 1, 2 * t + 1); }
};

// The cover model describes a 10 m footprint. A stem may land on the
// face below its shelf, even inside a nominally shallow cell. Test the
// actual SW–NE facet under each candidate in broken terrain. Full survey
// corrections are exact in 1/256 m, the unit of a bilinear quarter step.
struct Footing {
    int origin, dx, dy;
    unsigned weight = 15;

    Footing(const Grades::Stencil &grades, Elevations h, int s, int t, int stride = 1) {
        auto point = [&](int u, int v) {
            int lo = 4 * h.a + u * (h.b - h.a), hi = 4 * h.c + u * (h.d - h.c);
            int z = lo * 4 + v * (hi - lo);
            unsigned q = grades.at(u, v);
            weight &= q;
            // In unsurveyed ground use the host surface. Don't treat
            // synthesized erosion noise as evidence of lost vegetation.
            int correction = 2 * (int16_t(q) >> 4);
            unsigned alpha = q & 15;
            if (alpha == 15) {
                return z + correction;
            }
            int delta = correction * int(alpha);
            return z + (delta + (delta < 0 ? -7 : 7)) / 15;
        };
        int pitch = 40 * stride;
        int i = stride * (s / pitch), j = stride * (t / pitch);
        bool lower = s % pitch >= t % pitch;
        origin = point(i, j);
        int b = lower ? point(i + stride, j) : point(i, j + stride);
        int c = point(i + stride, j + stride);
        dx = lower ? b - origin : c - b;
        dy = lower ? c - b : b - origin;
    }

    int measure(int s, int t, int pitch) const {
        return origin * (2 * pitch) + dx * (2 * (s % pitch) + 1) + dy * (2 * (t % pitch) + 1);
    }

    unsigned middle(const Grades::Stencil &grades, Elevations h, int s, int t, int fine,
                    bool detailed) const {
        if (weight != 15) {
            return 0;
        }
        if (!detailed) {
            return PackedCrown::middle;
        }
        // Predict the 5 m terrain from the two adjacent scales, then
        // quantize the residual to 0 or ±.625 m. Compare four times
        // that residual in 1/20480 m against the .3125 m half step.
        int five = Footing(grades, h, s, t, 2).measure(s, t, 80);
        int b = s >= t ? h.b : h.c;
        int ten = h.a * 320 + (b - h.a) * (2 * std::max(s, t) + 1) +
                  (h.d - b) * (2 * std::min(s, t) + 1);
        int error = 2 * five - 3 * fine - 4 * ten;
        return (error >= -25600 ? 16u : 0u) | (error <= 25600 ? 16u << 16 : 0u);
    }

    // At 2.5 m pitch, 640 vertical units give a 45 degree slope.
    // Demand shallower ground on bright, weakly vegetated rock. Reserve
    // the steepest slopes for short trees with a strong canopy signal.
    bool supports(int signal, int height, int grade2) const {
        int limit = 600 + 100 * signal - std::clamp(4 * (height - 42), -64, 96);
        if (std::abs(dx) > limit || std::abs(dy) > limit) {
            return false;
        }
        int local = dx * dx + dy * dy;
        // A quarter of the area vote comes from the coarse neighbourhood
        // (grade in 1/320 units). Keep small benches on larger slopes.
        return local <= limit * limit && 3 * local + 4 * grade2 <= 4 * limit * limit;
    }
};

// The largest possible trunk flare spans 22 half-bins per side. Even a
// completely dry cell may straddle a wet neighbour. With all four codes
// >= 2400, soil remains above 2048.5 even if every outside code is 0,
// since the home cell still contributes at least (298/320)^2.
inline bool byWater(const uint16_t *p, int stride, int x, int y, int low) {
    if (low >= 2400) {
        return false;
    }
    if (low <= 2048 || x == 0 || y == 0 || x == gridSide - 2 || y == gridSide - 2) {
        return true;
    }
    for (int j = -1; j <= 2; j++) {
        const auto *q = p + j * stride;
        if (std::min({q[-1], q[0], q[1], q[2]}) <= 2048) {
            return true;
        }
    }
    return false;
}

// A bilinear patch attains its minimum at a corner. Include patch
// intersections and round the .085 R root flare out to whole 1/32 m bins.
bool dryFootprint(const uint16_t *p, int stride, int x, int y, Record tree) {
    int r = (tree.radius * 17 + 199) / 200;
    auto bounds = [r](int a) {
        int mid = 2 * a + 1;
        return std::array{mid - r, mid + r, mid < 160 ? 0 : 320};
    };
    auto u = bounds(tree.x), v = bounds(tree.y);
    int nx = 2 + (u[0] < 0 || u[1] > 320), ny = 2 + (v[0] < 0 || v[1] > 320);
    for (int j = 0; j < ny; j++) {
        int dy = (v[j] > 320) - (v[j] < 0);
        for (int i = 0; i < nx; i++) {
            int dx = (u[i] > 320) - (u[i] < 0);
            if (unsigned(x + dx) >= gridSide - 1 || unsigned(y + dy) >= gridSide - 1) {
                return false;
            }
            auto q = p + dx + stride * dy;
            Elevations patch{q[0], q[1], q[stride], q[stride + 1]};
            if (patch.sample(u[i] - 320 * dx, v[j] - 320 * dy) <= 2048 * 102400 + 51200) {
                return false;
            }
        }
    }
    return true;
}

// SR16R predicts the dominant species group in each 16 m cell. One fixed
// sample of the bilinear footprint per stem retains mixed edges.
struct Composition {
    const uint8_t *cells;
    unsigned origin, halfX, halfY, salt;

    Composition(unsigned region, unsigned page) : cells(library().species.data()) {
        // The UTM origins differ by half a cell in opposite axes. Pad the
        // maps by two samples, then subtract 8 m before adding [0,16) m.
        origin = region * tileSize + 1 + 8 * (page % 320) + side * (1 + 8 * (page / 320));
        halfX = region == unsigned(Region::fjord) ? 256 : 128;
        halfY = region == unsigned(Region::olden) ? 256 : 128;
        salt = mix(region * Survey::pages + page);
    }

    unsigned kind(Crown c, uint32_t xy) const {
        unsigned random = mix(salt ^ xy);
        unsigned x = (halfX + c.x + (random & 255)) >> 8;
        unsigned y = (halfY + c.y + ((random >> 8) & 255)) >> 8;
        unsigned n = origin + x + side * y;
        unsigned group = (cells[n >> 2] >> (2 * (n & 3))) & 3;
        // Mixture priors for no classification, spruce, pine and broadleaf.
        // Taller and narrower stems than R/H=.25 favour spruce. Keep an
        // admixture even inside homogeneous 16 m stands.
        constexpr int spruce[] = {35, 191, 14, 9}, conifer[] = {89, 215, 193, 27};
        int slender = std::clamp((4 * c.height - 3 * c.radius) / 3, -9, 26);
        int draw = int(random >> 24) - slender;
        return unsigned(draw >= spruce[group]) + unsigned(draw >= conifer[group]);
    }
};

template <class T> struct Output {
    std::span<T> records;
    Composition composition;
    uint32_t count{};
    int low = 1 << 30, high = -(1 << 30);

    // Keep the density test out of the measured and planted hot path.
    template <bool procedural = false>
    void emit(Crown c, Elevations soil, int s, int t, uint16_t cell, const Grades::Stencil &grades,
              bool detailed = true, int signal = 0, int grade2 = 0) {
        if constexpr (std::is_same_v<T, Crown>) {
            if (!detailed) {
                records[count++] = c;
                return;
            }
        }
        Footing foot(grades, soil, s, t);
        if (procedural && detailed && !foot.supports(signal, c.height, grade2)) {
            return;
        }
        if constexpr (std::is_same_v<T, Crown>) {
            records[count++] = c;
        } else {
            constexpr uint32_t scale = 320 * 320;
            auto sample = soil.interpolate(s, t);
            if (sample <= 2048 * scale + 32768) {
                return;
            }
            int fine = foot.measure(s, t, 40);
            int z = std::clamp((fine + 640) / 1280, 2049, 65535);
            uint32_t x = 32u * c.x + 16, y = 32u * c.y + 16;
            uint32_t xy = x | (y << 16);
            uint32_t site = (xy & ~PackedCrown::middle) |
                            foot.middle(grades, soil, s, t, fine, detailed);
            records[count++] = {site | composition.kind(c, xy) | leafOptics(cell),
                                z | (uint32_t(c.height) << 16) | (uint32_t(c.radius) << 24)};
            // In 1/240 m units the lower pad is .1 H and the upper
            // envelope is 1.15 H. Allow 25 cm plus one vertical code.
            // The coarse billboard root can follow a neighbouring facet.
            constexpr int reach = 16 * CrownRange::morphReach;
            int bottom = std::min({soil.a, soil.b, soil.c, soil.d, z - reach});
            int top = std::max({soil.a, soil.b, soil.c, soil.d, z + reach});
            low = std::min(low, 15 * bottom - 4 * c.height);
            high = std::max(high, 15 * top + 46 * c.height);
        }
    }

    CrownRange finish() const {
        if constexpr (std::is_same_v<T, Crown>) {
            return {count};
        } else {
            if (!count) {
                return {};
            }
            return {count, (low - 75) / 240.f - 128.f, (high + 75) / 240.f - 128.f};
        }
    }
};

template <class T>
CrownRange generate(std::span<T> out, const Terrain &field, const Survey &survey, Region region,
                    uint32_t page, std::span<const uint32_t> laneWords,
                    std::span<const Crown> observed) {
    const unsigned island = unsigned(region);
    if (island >= survey.cells.size() || page >= 320 * 320 ||
        survey.cells[island].size() != gridArea) {
        return {};
    }
    const auto *cells = survey.cells[island].data();
    const uint16_t *base = nullptr;
    int left = 0, bottom = 0;
    for (int j = 0; j < field.height / gridSide && !base; ++j) {
        for (int i = 0; i < field.width / gridSide; ++i) {
            if (field.regions.at(i, j) == region) {
                left = i * gridSide;
                bottom = j * gridSide;
                base = field.values.data() + gridSide * (i + j * field.width);
                break;
            }
        }
    }
    if (!base) {
        return {};
    }
    if (out.size() < crownCapacity) {
        throw std::length_error("Need crownCapacity records");
    }
    const int px = int(page % 320) * 128, py = int(page / 320) * 128;
    constexpr int west = 20480 + 2800, south = 20480 + 1000;
    const bool surveyed = region == Region::olden && !observed.empty() && px + 128 > west &&
                          py + 128 > south && px < west + 4096 && py < south + 4096;
    Output<T> output{out, {island, page}};
    if (surveyed) {
        auto rows = crownPage(observed, page - 160 * 321);
        if (rows.size() > out.size()) {
            throw std::length_error("Crowded measured page");
        }
        // Observed crowns in one 128 m page touch at most 14 x 14
        // survey cells. The file groups by page alone.
        Grades::Stencil cache[14][14];
        uint16_t ready[14]{};
        for (auto c : rows) {
            c.x = uint16_t(c.x + (west - px) * 16);
            c.y = uint16_t(c.y + (south - py) * 16);
            if constexpr (std::is_same_v<T, Crown>) {
                output.records[output.count++] = c;
            } else {
                int east = px * 16 + c.x, north = py * 16 + c.y;
                int x = east / 160, y = north / 160;
                int u = x - px / 10, v = y - py / 10;
                auto &grades = cache[v][u];
                if (!(ready[v] & (1u << u))) {
                    grades = field.grades.stencil(left + x, bottom + y);
                    ready[v] |= 1u << u;
                }
                auto p = base + x + y * field.width;
                output.emit(c, {p[0], p[1], p[field.width], p[field.width + 1]}, east % 160,
                            north % 160, cells[x + y * gridSide], grades);
            }
        }
        if (px >= west + 2 && px + 128 <= west + 4094 && py >= south + 2 &&
            py + 128 <= south + 4094) {
            return output.finish();
        }
    }
    const Library &lib = library();
    const auto buildings = village::pageAt(survey.clearance, int(island), px / 128, py / 128);
    const bool roads =
        laneWords.size() >= lanes::roots && (laneWords[island * 320 * 320 + page] >> 16);
    const int x0 = (px - 2) / 10, y0 = (py - 2) / 10;
    const int x1 = std::min(gridSide - 2, (px + 129) / 10);
    const int y1 = std::min(gridSide - 2, (py + 127) / 10);
    // Compare each placement against earlier unfiltered neighbours. Only
    // one row of history is needed, independent of page generation order.
    Cell rows[2][18]{};
    Stand stand;
    bool initialized = false;
    for (int y = y0; y <= y1; ++y) {
        Cell *row = rows[y & 1] + 1;
        Cell *previous = rows[1 - (y & 1)] + 1;
        for (int x = x0; x <= x1; ++x) {
            const int j = x - x0;
            Cell &tile = row[j];
            tile.east = tile.north = 0;
            uint16_t texel = cells[x + y * gridSide];
            unsigned cover = texel >> 12;
            if (!cover || ((texel >> 4) & 15) < 7) {
                continue;
            }
            const auto *p = base + x + y * field.width;
            int a = p[0], b = p[1], c = p[field.width], d = p[field.width + 1];
            int h = a + b + c + d - 4 * 2048;
            int dx = b + d - a - c, dy = c + d - a - b;
            if (h <= 0 || h >= 1000 * 64 || float(dx) * dx + float(dy) * dy > 560.f * 560.f) {
                continue;
            }
            uint32_t id = (x + y * gridSide) + island * gridArea;
            uint32_t random = mix(id ^ 0xbb67ae85u);
            // Share a stand's maturity in nearby cells without hard square edges.
            if (!initialized) {
                stand.prepare(x0, y0, island);
                initialized = true;
            }
            // Dense neighbours predict taller stands even at fixed local
            // cover. Recenter the four-sample mean on the training data.
            float residual = 0;
            if (x >= 2 && y >= 2 && x < gridSide - 2 && y < gridSide - 2) {
                constexpr float expected[]{0,    2.0f, 3.2f, 4.2f,  4.8f,  5.4f,  6.2f,  7.f,
                                           7.8f, 8.6f, 9.5f, 10.4f, 11.2f, 12.1f, 12.8f, 13.4f};
                const auto *q = cells + x + y * gridSide;
                int total = (q[-2] >> 12) + (q[2] >> 12) + (q[-2 * gridSide] >> 12) +
                            (q[2 * gridSide] >> 12);
                residual = .25f * total - expected[cover];
            }
            unsigned rank = stand.rank(x, y, random, residual);
            unsigned band = (h > 300 * 64) + (h > 600 * 64) + (h > 800 * 64);
            unsigned k = (band * 16 + cover) * 64 + rank;
            int ox = (x * 10 - px) * 16, oy = (y * 10 - py) * 16;
            unsigned sym = (random >> 4) & 7;
            tile.samples = lib.oriented.data() + sym * lib.stride + lib.begin[k];
            tile.vary(lib.masks[sym][k], random);
            int n = lib.begin[k + 1] - lib.begin[k];
            if (!n || ox <= -160 || oy <= -160 || ox >= 2048) {
                continue;
            }
            if (output.count + unsigned(n) > out.size()) {
                throw std::length_error("Crowded mixed page");
            }
            bool wet = byWater(p, field.width, x, y, std::min({a, b, c, d}));
            int grade2 = dx * dx + dy * dy;
            bool broken = grade2 >= 192 * 192 || std::abs(a + d - b - c) >= 96;
            int index = (texel >> 4) & 15, bright = texel & 15;
            int signal = std::clamp(2 * (index - 10) + std::min(7, int(cover)) -
                                        std::max(0, bright - 7),
                                    0, 8);
            const auto grades = broken || std::is_same_v<T, PackedCrown>
                                    ? field.grades.stencil(left + x, bottom + y)
                                    : Grades::Stencil{};
            for (int i = 0; i < n; ++i) {
                auto tree = tile.point(unsigned(i));
                int s = tree.x, t = tree.y;
                int xx = ox + s, yy = oy + t;
                if (unsigned(xx) >= 2048 || unsigned(yy) >= 2048) {
                    continue;
                }
                if (surveyed && unsigned(xx + (px - west) * 16 - 24) < 65536 - 48 &&
                    unsigned(yy + (py - south) * 16 - 24) < 65536 - 48) {
                    continue;
                }
                if (s < 24 && row[j - 1].west(s, t)) {
                    continue;
                }
                if (t < 24 &&
                    (previous[j].south(s, t) || (s < 24 && previous[j - 1].south(s + 160, t)) ||
                     (s >= 136 && previous[j + 1].south(s - 160, t)))) {
                    continue;
                }
                if (wet && !dryFootprint(p, field.width, x, y, tree)) {
                    continue;
                }
                if (roads) {
                    double gap = lanes::clearance(laneWords, int(island), px + (xx + .5) / 16,
                                                  py + (yy + .5) / 16);
                    if (gap < std::max(.35, tree.radius * (.085 / 32))) {
                        continue;
                    }
                }
                // Keep the entire crown clear of roofs. The largest
                // representable radius remains below the 8 m page halo.
                double r = tree.radius / 32.;
                if (buildings && buildings.clearance((xx + .5) / 16., (yy + .5) / 16., .55 * r) <
                                     std::max(.56, .45 * r)) {
                    continue;
                }
                output.template emit<true>({uint16_t(xx), uint16_t(yy), tree.height, tree.radius},
                                           {a, b, c, d}, s, t, texel, grades, broken, signal, grade2);
            }
        }
    }
    // Measured woodland already has complete coverage inside its footprint.
    // In generated areas emit planted roots with the same height bounds, LOD
    // and shadow path as natural crowns. No per-page allocation or draw call.
    if (!survey.planted.empty()) {
        auto key = island * Survey::pages + page;
        auto at = std::lower_bound(survey.planted.begin(), survey.planted.end(), key,
                                   [](auto &q, uint32_t k) { return q.key < k; });
        for (; at != survey.planted.end() && at->key == key; ++at) {
            if (output.count >= out.size()) {
                throw std::length_error("Crowded planted forest page");
            }
            auto tree = at->tree;
            int x = px * 16 + tree.x, y = py * 16 + tree.y;
            if (x >= (gridSide - 1) * 160 || y >= (gridSide - 1) * 160) {
                continue;
            }
            auto p = base + x / 160 + (y / 160) * field.width;
            output.emit(tree, {p[0], p[1], p[field.width], p[field.width + 1]}, x % 160, y % 160,
                        cells[x / 160 + (y / 160) * gridSide],
                        field.grades.stencil(left + x / 160, bottom + y / 160));
        }
    }
    return output.finish();
}
} // namespace

void warmCrowns() {
    (void)library();
}

std::size_t fillCrowns(std::span<Crown> out, const Terrain &field, const Survey &survey,
                       Region region, uint32_t page, std::span<const uint32_t> laneWords,
                       std::span<const Crown> observed) {
    return generate(out, field, survey, region, page, laneWords, observed).count;
}

CrownRange fillCrownPage(std::span<PackedCrown> out, const Terrain &field, const Survey &survey,
                         Region region, uint32_t page, std::span<const uint32_t> laneWords,
                         std::span<const Crown> observed) {
    return generate(out, field, survey, region, page, laneWords, observed);
}
} // namespace fly
