// Derive a sparse, geometry-only world index. Credit and inputs in README.md.
#include "lanes.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <zstd.h>

using namespace fly;
using namespace fly::lanes;

namespace {
constexpr int pitch = 32, side = rootSide * pageSide;
static_assert(side * pitch == regionWidth);
constexpr std::array kinds{"trail", "track",   "gravel", "walk",
                           "paved", "highway", "stream", "creek"};

struct P {
    double x, y;

    P operator-(P v) const { return {x - v.x, y - v.y}; }

    P operator+(P v) const { return {x + v.x, y + v.y}; }

    P operator*(double k) const { return {x * k, y * k}; }

    bool operator==(P v) const { return x == v.x && y == v.y; }

    double norm2() const { return x * x + y * y; }

    double len() const { return std::sqrt(norm2()); }
};

struct Stroke {
    P a, b;
    double width;
    unsigned kind;
};

struct Copy {
    uint32_t cell, a, b;
};

struct Stats {
    int raw{}, fitted{}, used{};
    double input{}, length{}, squareError{}, maximum{};
};

// Clip only the distant ends of long segments. Six metres of filter support,
// 0.6 m of verge and the whole road radius all fit in the guard area.
bool intersect(double x, double d, double pad, double &lo, double &hi) {
    if (std::abs(d) < 1.e-10) {
        return x >= -pad && x <= pitch + pad;
    }
    double a = (-pad - x) / d, b = (pitch + pad - x) / d;
    lo = std::max(lo, std::min(a, b));
    hi = std::min(hi, std::max(a, b));
    return lo <= hi;
}

uint32_t encode(P p) {
    auto coord = [](double x) {
        long q = std::lround((x + 16) * 32);
        if (q < 0 || q > 2047) {
            throw std::runtime_error("Lane endpoint outside guard area");
        }
        return uint32_t(q);
    };
    return coord(p.x) | (coord(p.y) << 11);
}

struct Index {
    std::vector<Copy> copies;
    std::array<Stats, kinds.size()> stats{};
    unsigned region{};
    Terrain terrain;

    void segment(Stroke s, double phase, unsigned style) {
        P v = s.b - s.a, mid = s.a + v * .5;
        if (terrain.elevation(mid.x, mid.y) < -2. && terrain.elevation(s.a.x, s.a.y) < -2. &&
            terrain.elevation(s.b.x, s.b.y) < -2.) {
            return;
        }
        s.a = s.a + P{20480, 20480};
        s.b = s.b + P{20480, 20480};
        double length = v.len();
        if (length < .025) {
            return;
        }
        stats[s.kind].used++;
        stats[s.kind].length += length;
        auto width = uint32_t(std::clamp(std::lround(s.width * 20), 1l, 255l));
        // Style is applied only after simplification. Ground clearance and
        // ecological exclusions are therefore bit-identical to the dry pack.
        unsigned paint = 0;
        if (style) {
            s.kind = 4 + ((style - 1) >> 2);
            paint = (style - 1) & 3;
        }
        double pad = width * .025 + 6.65;
        int x0 = int(std::floor((std::min(s.a.x, s.b.x) - pad) / pitch));
        int y0 = int(std::floor((std::min(s.a.y, s.b.y) - pad) / pitch));
        int x1 = int(std::floor((std::max(s.a.x, s.b.x) + pad) / pitch));
        int y1 = int(std::floor((std::max(s.a.y, s.b.y) + pad) / pitch));
        for (int y = std::max(0, y0); y <= std::min(side - 1, y1); ++y) {
            for (int x = std::max(0, x0); x <= std::min(side - 1, x1); ++x) {
                P a = s.a - P{double(x * pitch), double(y * pitch)};
                double lo = 0., hi = 1.;
                if (!intersect(a.x, v.x, pad, lo, hi) || !intersect(a.y, v.y, pad, lo, hi)) {
                    continue;
                }
                // Clip each duplicate to an identical, larger guard box,
                // minimizing phase and direction error at page boundaries.
                lo = 0.;
                hi = 1.;
                intersect(a.x, v.x, 15.95, lo, hi);
                intersect(a.y, v.y, 15.95, lo, hi);
                unsigned p = encode(a + v * lo), q = encode(a + v * hi);
                if (p == q) {
                    continue;
                }
                double period = s.kind == 5 ? 12. : 6.;
                unsigned arc =
                    uint32_t(std::llround((phase + lo * length) * (128. / period))) & 127;
                auto offset = ((paint << 7) | arc);
                unsigned root = (region * rootSide + y / 4) * rootSide + x / 4;
                unsigned cell = (y & 3) * 4 + (x & 3);
                copies.push_back({root * 16 + cell, p | (width << 22) | ((s.kind & 3) << 30),
                                  q | (offset << 22) | ((s.kind >> 2) << 31)});
            }
        }
    }

    // Subdecimetre simplification on hard surfaces. Every source vertex is
    // tested against a finite segment. Width and class changes split chains.
    void chain(const std::vector<P> &points, const std::vector<unsigned> &styles, double width,
               unsigned kind, double &phase) {
        if (points.size() < 2) {
            return;
        }
        auto &stat = stats[kind];
        double limit = (kind <= 1 || kind >= 6) ? .15 : .075;
        auto fit = [&](auto &self, size_t first, size_t last) -> void {
            P a = points[first], b = points[last], v = b - a;
            double length2 = std::max(v.norm2(), 1.e-12);
            double maximum = 0., sum = 0.;
            size_t split = first + 1;
            for (size_t i = first + 1; i < last; i++) {
                P p = points[i] - a;
                double t = std::clamp((v.x * p.x + v.y * p.y) / length2, 0., 1.);
                double d2 = (p - v * t).norm2();
                sum += d2;
                if (d2 > maximum) {
                    maximum = d2;
                    split = i;
                }
            }
            if (last > first + 1 && maximum > limit * limit) {
                self(self, first, split);
                self(self, split, last);
                return;
            }
            stat.maximum = std::max(stat.maximum, std::sqrt(maximum));
            stat.squareError += sum;
            stat.fitted++;
            // Assign the length-majority marking to a simplified piece.
            std::array<double, 9> present{};
            for (size_t j = first; j < last; ++j) {
                present[styles.at(j)] += (points[j + 1] - points[j]).len();
            }
            unsigned style =
                unsigned(std::max_element(present.begin(), present.end()) - present.begin());
            segment({a, b, width, kind}, phase, style);
            phase = std::fmod(phase + v.len(), 12.);
        };
        fit(fit, 0, points.size() - 1);
    }

    void ingest(const std::string &path, bool marked = true) {
        std::ifstream in(path);
        if (!in) {
            throw std::runtime_error("Missing " + path);
        }
        std::vector<P> points;
        std::vector<unsigned> styles;
        unsigned style;
        Stroke s{};
        double width = 0, phase = 0;
        unsigned kind = 0;
        std::string profile;
        while (in >> s.a.x >> s.a.y >> s.b.x >> s.b.y >> s.width >> profile) {
            style = 0;
            if (marked && (!(in >> style) || style > 8)) {
                throw std::runtime_error("Missing or invalid marking profile");
            }
            auto k = std::find(kinds.begin(), kinds.end(), profile);
            if (k == kinds.end() || s.width <= 0 || s.width > 18 || !std::isfinite(s.width) ||
                std::max(s.a.norm2(), s.b.norm2()) > 2 * 20480. * 20480.) {
                throw std::runtime_error("Invalid lane geometry");
            }
            s.kind = unsigned(k - kinds.begin());
            auto &stat = stats[s.kind];
            stat.raw++;
            stat.input += (s.b - s.a).len();
            bool gap = points.empty() || !(s.a == points.back()) || s.kind != kind;
            if (gap || s.width != width) {
                chain(points, styles, width, kind, phase);
                points.clear();
                styles.clear();
                if (gap) {
                    phase = 0.;
                }
                width = s.width;
                kind = s.kind;
                points.push_back(s.a);
            }
            points.push_back(s.b);
            styles.push_back(style);
        }
        if (!in.eof()) {
            throw std::runtime_error("Malformed " + path);
        }
        chain(points, styles, width, kind, phase);
    }

    std::vector<uint32_t> flatten() {
        std::stable_sort(copies.begin(), copies.end(),
                         [](auto a, auto b) { return a.cell < b.cell; });
        std::vector<uint32_t> words(roots);
        uint32_t pages = 0, unique = 0, high = 0;
        std::array<unsigned, 256> histogram{};
        for (auto c : copies) {
            unsigned root = c.cell / 16;
            if (!words[root]) {
                if (pages >= 65536) {
                    throw std::runtime_error("Too many lane pages");
                }
                words[root] = pages++;
            }
            words[root] |= 1u << (16 + c.cell % 16);
        }
        words.reserve(roots + 16 * pages + 2 * copies.size());
        words.resize(roots + 16 * pages);
        for (size_t i = 0; i < copies.size();) {
            size_t j = i;
            unsigned cell = copies[i].cell;
            while (j < copies.size() && cell == copies[j].cell) {
                j++;
            }
            unsigned count = unsigned(j - i);
            if (count > 255 || words.size() / 2 > 0xffffff) {
                throw std::runtime_error("Lane cell overflow");
            }
            unsigned page = words[cell / 16] & 65535;
            words[roots + page * 16 + cell % 16] = (uint32_t(words.size() / 2) << 8) | count;
            ++histogram[count];
            ++unique;
            high = std::max(high, count);
            for (; i < j; i++) {
                words.push_back(copies[i].a);
                words.push_back(copies[i].b);
            }
        }
        auto p = [&](double k) {
            unsigned n = 0;
            for (int i = 1; i < 256; i++) {
                if ((n += histogram[i]) >= k * unique) {
                    return i;
                }
            }
            return 0;
        };
        for (unsigned i = 0; i < kinds.size(); i++) {
            auto &s = stats[i];
            if (!s.raw) {
                continue;
            }
            printf(
                "%-7s %6d -> %6d -> %6d | %6.1f -> %6.1f km | vertex error rms %.4f max %.4f m\n",
                kinds[i], s.raw, s.fitted, s.used, s.input * .001, s.length * .001,
                std::sqrt(s.squareError / s.raw), s.maximum);
        }
        printf(
            "%u pages, %u active cells, %zu copies | count mean %.3f p50 %d p95 %d p99 %d max %u\n",
            pages, unique, copies.size(), double(copies.size()) / std::max(1u, unique), p(.5),
            p(.95), p(.99), high);
        validate(words);
        return words;
    }
};

void save(const std::vector<uint32_t> &words, const char *path) {
    std::vector<uint8_t> compressed(ZSTD_compressBound(words.size() * 4));
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> c(ZSTD_createCCtx(), ZSTD_freeCCtx);
    if (!c || ZSTD_isError(ZSTD_CCtx_setParameter(c.get(), ZSTD_c_compressionLevel, 12)) ||
        ZSTD_isError(ZSTD_CCtx_setParameter(c.get(), ZSTD_c_checksumFlag, 1))) {
        throw std::runtime_error("Lane encoder unavailable");
    }
    size_t bytes = ZSTD_compress2(c.get(), compressed.data(), compressed.size(), words.data(),
                                  words.size() * 4);
    if (ZSTD_isError(bytes)) {
        throw std::runtime_error("Lane compression failed");
    }
    uint32_t header[2] = {magic, uint32_t(words.size())};
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(header), 8);
    out.write(reinterpret_cast<const char *>(compressed.data()), bytes);
    out.close();
    if (!out || read(path) != words) {
        throw std::runtime_error("Lane verification failed");
    }
    printf("Packed %zu bytes -> %zu bytes\n", words.size() * 4, bytes + 8);
}
} // namespace

int main(int argc, char **argv) try {
    std::string_view flag = argc == 3 ? argv[2] : "";
    if (argc < 2 || argc > 3 || (!flag.empty() && flag != "--runoff" && flag != "--access" && flag != "--gates")) {
        throw std::runtime_error("lanes-build OUTPUT [--access|--gates|--runoff]");
    }
    Index index;
    index.copies.reserve(600000);
    for (auto name : {"fjord", "olden"}) {
        std::string base = std::string(".cache/lanes/v02/") + name;
        auto file = std::string("assets/") + name + ".efh";
        const char *map = file.c_str();
        index.terrain.load({&map, 1}, 1);
        index.ingest(base + (index.region == 1 ? "-bridge.tsv" : "-metric.tsv"));
        if ((flag == "--access" || flag == "--gates") && index.region == 1) {
            index.ingest(".cache/lanes/driveways.tsv", false);
            if (flag == "--gates") {
                index.ingest(".cache/plots/gatepaths.tsv", false);
            }
        } else if (flag == "--runoff") {
            index.ingest(std::string(".cache/lanes/") + name + "-runoff.tsv", false);
        }
        index.region++;
    }
    save(index.flatten(), argv[1]);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
