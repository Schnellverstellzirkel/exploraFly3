// Derive compact barrier stations from NVDB object types 5 and 14. See README.
#include "lanes.hpp"
#include "terrain.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
struct Link {
    V3 a, t;
    double span, r;
};

struct Station {
    V3 p, normal;
    double r, shoulder, slope;
    bool ok;
};

struct RangeRecord {
    unsigned first, last;
    std::string kind;
    int id;
};

struct Observation {
    V3 a, b;
    std::string kind;
    int id;
};

struct Bridge {
    V3 centre, axis;
    double half, width;
};

struct World {
    Terrain field;
    std::vector<uint32_t> words;
    std::vector<Link> lines;
    std::vector<Bridge> bridges;

    void load(const char *path) {
        const char *tile = "assets/olden.efh";
        field.load({&tile, 1}, 1);
        words = lanes::read(path);
        std::ifstream in(".cache/lanes/olden-bridge.tsv");
        V3 a, b;
        double w;
        std::string material;
        while (in >> a.x >> a.y >> b.x >> b.y >> w >> material) {
            if ((material != "paved" && material != "highway") || a.x < 2700 || a.x > 7000 ||
                a.y < 850 || a.y > 5250) {
                continue;
            }
            lines.push_back({a, unit(b - a), length(b - a), w * .5});
        }
        if (!in.eof() || lines.empty()) {
            throw std::runtime_error("Missing primary links");
        }
        int id, steel;
        double extent, span;
        std::ifstream structures(".cache/lanes/bridges.tsv");
        while (structures >> id >> a.x >> a.y >> b.x >> b.y >> extent >> span >> w >> steel) {
            bridges.push_back({(a + b) * .5, unit(b - a), extent * .5, w});
        }
        if (!structures.eof() || bridges.size() != 3) {
            throw std::runtime_error("No bridge locations");
        }
    }

    double signedGap(V3 p) const { return lanes::clearance(words, 1, p.x + 20480., p.y + 20480.); }

    double ground(V3 p) const {
        return erosion::ground(field, p.x, p.y, {}, double(patchSide) / patchCells).height;
    }

    Station fit(V3 p, V3 t) const {
        if (p.x < 2802 || p.x > 6894 || p.y < 1002 || p.y > 5094) {
            return {};
        }
        double score = 1.e30, r = 0.;
        V3 q;
        for (auto &line : lines) {
            V3 d = p - line.a;
            if (norm2(d) > std::pow(line.span + 8., 2)) {
                continue;
            }
            double parallel = std::abs(dot(t, line.t));
            if (parallel < .71) {
                continue;
            }
            auto u = std::clamp(dot(d, line.t), 0., line.span);
            V3 foot = line.a + line.t * u;
            double gap = length(foot - p);
            if (gap < .85 || gap > line.r + 2.7) {
                continue;
            }
            double error = std::abs(gap - line.r - .27) + .6 * (1. - parallel);
            if (error < score) {
                q = foot;
                r = line.r;
                score = error;
            }
        }
        if (!r) {
            return {};
        }
        V3 lateral = cross(zenith, t);
        if (dot(lateral, p - q) < 0) {
            lateral = -lateral;
        }
        if (dot(lateral, p - q) < .75 * length(p - q)) {
            return {};
        }
        V3 m = p;
        double gap = signedGap(m);
        if (gap > 1.3) {
            m -= lateral * (gap - 1.1);
        }
        for (int i = 0; i < 3; i++) {
            gap = signedGap(m);
            if (gap >= .31) {
                break;
            }
            m += lateral * (.36 - gap);
        }
        gap = signedGap(m);
        if (gap < .20 || gap > 1.5 || length(m - p) > 1.65 || ground(m) < .14) {
            return {};
        }
        for (auto &bridge : bridges) {
            V3 d = m - bridge.centre;
            if (std::abs(dot(d, bridge.axis)) < bridge.half + 17.5 &&
                std::abs(dot(d, cross(zenith, bridge.axis))) < bridge.width * .5 + 3.) {
                return {};
            }
        }
        return {m, lateral, r, gap, 1., true};
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::runtime_error("guards INPUT_EFL > engine/lanes_rail.inc");
    }
    World w;
    w.load(argv[1]);
    std::vector<RangeRecord> records;
    std::vector<Observation> links;
    std::vector<Station> points;
    std::ifstream in(".cache/lanes/low/barriers.tsv");
    int id, start, end, count;
    double spacing;
    std::string mat;
    double kilometres = 0., drift2 = 0., worst = 0.;
    size_t adjusted = 0;
    while (in >> id >> mat >> spacing >> start >> end >> count) {
        if (count < 2 || count > 4096) {
            throw std::runtime_error("Bad rail");
        }
        std::vector<V3> line(count);
        std::vector<double> arc(count);
        for (int i = 0; i < count; i++) {
            if (!(in >> line[i].x >> line[i].y)) {
                throw std::runtime_error("Truncated roadside barrier");
            }
            if (i) {
                arc[i] = arc[i - 1] + length(line[i] - line[i - 1]);
            }
        }
        links.push_back({line.front(), line.back(), mat, id});
        if (mat == "bridge" || mat == "wall" || arc.back() < 8.) {
            continue;
        }
        int n = std::max(2, int(std::round(arc.back() / spacing)));
        auto at = [&](double s) {
            s = std::clamp(s, 0., arc.back());
            size_t j = std::min(arc.size() - 1,
                                size_t(std::upper_bound(arc.begin(), arc.end(), s) - arc.begin()));
            double lambda = (s - arc[j - 1]) / std::max(1.e-6, arc[j] - arc[j - 1]);
            return line[j - 1] + (line[j] - line[j - 1]) * lambda;
        };
        std::vector<Station> samples;
        for (int i = 0; i <= n; i++) {
            double s = arc.back() * i / n;
            V3 p = at(s);
            auto t = unit(at(s + 2.8) - at(s - 2.8));
            auto sample = w.fit(p, t);
            if (sample.ok) {
                double drift = length(sample.p - p);
                drift2 += drift * drift;
                worst = std::max(worst, drift);
                adjusted++;
            }
            samples.push_back(sample);
        }
        // Keep real terminal type where the original endpoint survived.
        // A drop is confined to the last 8 m of a recorded ground return.
        if (mat != "concrete") {
            for (int i = 0; i <= n; i++) {
                double s = arc.back() * i / n;
                if (start) {
                    samples[i].slope = std::min(samples[i].slope, s / 8.);
                }
                if (end) {
                    samples[i].slope = std::min(samples[i].slope, (arc.back() - s) / 8.);
                }
            }
        }
        auto valid = [&](int i) {
            const auto &a = samples[i], &b = samples[i + 1];
            if (!a.ok || !b.ok || dot(a.normal, b.normal) < .82) {
                return false;
            }
            V3 v = b.p - a.p;
            if (std::abs(dot(unit(v), a.normal)) > .58) {
                return false;
            }
            if (length(v) < 1.1 || length(v) > 5.5) {
                return false;
            }
            for (int k = 1; k < 16; k++) {
                V3 p = a.p + v * (k / 16.);
                if (w.signedGap(p) < .12 || w.ground(p) < .10) {
                    return false;
                }
            }
            return std::abs(w.ground(a.p) - w.ground(b.p)) < .32 * length(v);
        };
        for (int i = 0; i < n;) {
            if (!valid(i)) {
                i++;
                continue;
            }
            int j = i;
            while (j < n && valid(j)) {
                j++;
            }
            if ((j - i) * spacing >= 7.) {
                int first = int(points.size());
                for (int k = i; k <= j; k++) {
                    if (k > i) {
                        kilometres += .001 * length(samples[k].p - samples[k - 1].p);
                    }
                    points.push_back(samples[k]);
                }
                records.push_back({unsigned(first), unsigned(points.size() - 1), mat, id});
            }
            i = j;
        }
    }
    if (!in.eof() || records.empty()) {
        throw std::runtime_error("No barrier input");
    }
    std::fprintf(stderr,
                 "Selected %zu runs, %zu stations, %.3f km. %zu matched positions, correction rms "
                 "%.3f m max %.3f m\n",
                 records.size(), points.size(), kilometres, adjusted, std::sqrt(drift2 / adjusted),
                 worst);
    std::printf(
        "// Generated by research/lanes/guards.cpp from Statens vegvesen NVDB VT5 and VT14.\n"
        "// See research/lanes/README.md for licence and modelling limits.\n"
        "constexpr Station stations[] = {\n");
    for (auto &s : points) {
        int x = int(std::lround((s.p.x - 4848.) * 16));
        int y = int(std::lround((s.p.y - 3048.) * 16));
        int fx = int(std::lround(127 * s.normal.x)), fy = int(std::lround(127 * s.normal.y));
        int off = int(std::lround(s.shoulder * 128)), r = int(std::lround(s.r * 32)),
            z = int(std::lround(s.slope * 255));
        if (std::max(std::abs(x), std::abs(y)) > 32767 || off < 0 || off > 255 || r < 0 ||
            r > 255) {
            throw std::runtime_error("Guard station outside representation");
        }
        std::printf("    {%d, %d, %d, %d, %d, %d, %d},\n", x, y, fx, fy, off, r, z);
    }
    std::printf("};\nconstexpr Run runs[] = {\n");
    for (auto &r : records) {
        std::printf("    {%u, %u, Barrier::%s}, // NVDB %d\n", r.first, r.last, r.kind.c_str(),
                    r.id);
    }
    std::printf("};\nconstexpr Join joins[] = {\n");
    // Match the raw end of an observed rail to an observed bridge rail.
    // Permit a split by one contiguous NVDB segment of the same kind.
    for (unsigned k = 0; k < w.bridges.size(); k++) {
        const auto &span = w.bridges[k];
        for (int dir : {-1, 1}) {
            for (int sign : {-1, 1}) {
                V3 t = span.axis * dir, n = cross(zenith, span.axis) * sign;
                V3 kerb = span.centre + t * span.half + n * (.5 * span.width - .21);
                double best = 1.e30;
                int index = -1, via = 0;
                for (const auto &portal : links) {
                    if (portal.kind != "bridge") {
                        continue;
                    }
                    for (auto portalEnd : {portal.a, portal.b}) {
                        if (std::abs(dot(portalEnd - kerb, t)) > 6. ||
                            std::abs(dot(portalEnd - kerb, n)) > 2.2 ||
                            dot(portalEnd - span.centre, n) < .9) {
                            continue;
                        }
                        for (const auto &leg : links) {
                            if (leg.kind == "bridge" || leg.kind == "wall") {
                                continue;
                            }
                            double a = length(leg.a - portalEnd), b = length(leg.b - portalEnd);
                            if (std::min(a, b) > .6) {
                                continue;
                            }
                            auto outside = a < b ? leg.b : leg.a;
                            for (const auto &link : links) {
                                if (link.kind != leg.kind ||
                                    (link.id != leg.id &&
                                     std::min(length(link.a - outside), length(link.b - outside)) >
                                         .6)) {
                                    continue;
                                }
                                for (auto &record : records) {
                                    if (record.id != link.id) {
                                        continue;
                                    }
                                    for (unsigned i : {record.first, record.last}) {
                                        V3 p = points[i].p - kerb;
                                        double d = dot(p, t), line = std::abs(dot(p, n));
                                        if (d < 15. || d > 32. || line > 4. ||
                                            dot(n, points[i].normal) < .67) {
                                            continue;
                                        }
                                        V3 v = points[i == record.first ? i + 1 : i - 1].p -
                                               points[i].p;
                                        if (dot(unit(v), t) < .5) {
                                            continue;
                                        }
                                        if (d < best) {
                                            index = int(i);
                                            via = leg.id;
                                            best = d;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                if (index >= 0) {
                    std::printf("    {%d, %u, %d, %d}, // NVDB %d\n", index, k, dir, sign, via);
                    std::fprintf(stderr, "Join %u %d %d via %d to %d (%.1f m)\n", k, dir, sign, via,
                                 index, best);
                }
            }
        }
    }
    std::printf("};\n");
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
