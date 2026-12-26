// Constrain horizontal N50 streams to the loaded 10m relief. No terrain
// alteration. Input measurements and licence are described in README.md.
#include "terrain.hpp"
#include "lanes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <vector>

using namespace fly;

namespace {
constexpr int steps = 5, states = steps * 2 + 1;

struct State {
    double cost = 1.e30, z = 0.;
    int previous = steps;
};

struct Station {
    Point p;
    V3 side;
    std::array<State, states> choices{};
};

struct Stats {
    double surveyed{}, unwarped{}, accepted{}, shifted2{}, rise[2]{}, mismatch[2]{}, keptRise{},
        buried{};
    unsigned chains{}, stations{}, active{};
};

double sq(double x) {
    return x * x;
}

bool interior(Point p) {
    // See tools/coast.cpp. The centre has measured grades before the warp.
    return sq(sq(p.x / 10680.)) + sq(sq(p.y / 10680.)) < 1.;
}

struct Map {
    std::span<const uint32_t> roads;
    Terrain field;
    Stats stats;
    std::ofstream out, baseline;

    double h(Point p) const { return field.elevation(p.x, p.y); }

    // Sample by arc length. Preserve all original chain junctions.
    std::vector<Station> resample(const std::vector<Point> &points) const {
        std::vector<double> s(points.size());
        for (size_t i = 1; i < points.size(); i++) {
            s[i] = s[i - 1] + length(points[i] - points[i - 1]);
        }
        size_t count = std::max(1l, std::lround(s.back() / 9.));
        std::vector<Station> q(count + 1);
        for (size_t j = 0, i = 1; j <= count; j++) {
            double t = s.back() * j / count;
            while (i + 1 < s.size() && t > s[i]) {
                ++i;
            }
            q[j].p =
                points[i - 1] + (points[i] - points[i - 1]) * ((t - s[i - 1]) / (s[i] - s[i - 1]));
        }
        if (h(q.front().p) < h(q.back().p)) {
            std::reverse(q.begin(), q.end());
        }
        for (size_t j = 0; j <= count; j++) {
            V3 t = q[std::min(count, j + 1)].p - q[j ? j - 1 : 0].p;
            q[j].side = unit(cross(zenith, t));
        }
        return q;
    }

    // A chain-wide minimum-cost alignment. Track the low point of a
    // transverse valley section with a quadratic offset and steering prior.
    // Elevation alone would pull an oblique stream far down a hillside.
    std::vector<Point> align(std::vector<Station> &q) const {
        q.front().choices[steps] = {0., h(q.front().p), steps};
        for (size_t j = 1; j < q.size(); j++) {
            auto &station = q[j];
            for (int i = 0; i < states; i++) {
                if (j + 1 == q.size() && i != steps) {
                    continue;
                }
                Point p = station.p + station.side * double(i - steps);
                State &s = station.choices[i];
                s.z = h(p);
                double l = h(p + station.side * 10.), r = h(p - station.side * 10.);
                double depression = std::clamp(std::min(l, r) - s.z, -3., 3.);
                double crossFall = std::min(5., std::abs(l - r));
                double local = .04 * sq(i - steps) - .63 * depression + .12 * crossFall;
                for (int k = std::max(i - 4, 0); k < std::min(i + 5, states); k++) {
                    const auto &last = q[j - 1].choices[k];
                    double uphill = std::max(0., s.z - last.z);
                    double score = last.cost + local + .13 * sq(i - k) + 4. * sq(uphill);
                    if (score < s.cost) {
                        s = {score, s.z, k};
                    }
                }
            }
        }
        std::vector<int> offsets(q.size());
        int winner = steps;
        for (size_t j = q.size(); j-- > 0;) {
            offsets[j] = winner - steps;
            winner = q[j].choices[winner].previous;
        }
        std::vector<Point> corrected(q.size());
        for (size_t j = 0; j < q.size(); j++) {
            double shift = offsets[j];
            if (j && j + 1 < q.size()) {
                shift += .2 * (offsets[j - 1] + offsets[j + 1] - 2 * offsets[j]);
            }
            corrected[j] = q[j].p + q[j].side * shift;
        }
        return corrected;
    }

    // Integrate local uphill distance along the bilinear surface every metre.
    // Endpoint descent alone misses a crest or a depression within a cell.
    double rise(Point a, Point b) const {
        int n = std::max(1, int(std::ceil(length(b - a))));
        double last = h(a), up = 0.;
        for (int i = 1; i <= n; i++) {
            double z = h(a + (b - a) * (double(i) / n));
            up += std::max(0., z - last);
            last = z;
        }
        return up;
    }

    static void emit(std::ofstream &file, Point a, Point b, int kind) {
        file << a.x << '\t' << a.y << '\t' << b.x << '\t' << b.y << '\t'
             << (kind == 2 ? "1.75\tstream\n" : "6.70\tcreek\n");
    }

    void acrossRoads(Point a, Point b, int kind) {
        // Make culverts a world-space exclusion, avoiding a wet/dry
        // priority branch inside every GPU distance query. The margin
        // includes the road verge, simplification and half a sample.
        double radius = kind == 2 ? .875 : 3.35;
        int n = int(std::ceil(2. * length(b - a)));
        int first = -1;
        auto point = [&](int i) { return a + (b - a) * (double(i) / n); };
        stats.buried += length(b - a);
        for (int i = 0; i <= n + 1; i++) {
            Point p = point(i);
            if (i <= n && lanes::clearance(roads, int(field.regions.at(0, 0)), p.x + 20480.,
                                           p.y + 20480.) > radius + .80) {
                if (first < 0) {
                    first = i;
                }
                continue;
            }
            if (first >= 0 && first < i - 1) {
                auto u = point(first), v = point(i - 1);
                emit(out, u, v, kind);
                stats.accepted += length(v - u);
                stats.buried -= length(v - u);
                stats.keptRise += rise(u, v);
            }
            first = -1;
        }
    }

    void chain(const std::vector<Point> &points, int kind) {
        if (points.size() < 2) {
            return;
        }
        auto q = resample(points);
        auto route = align(q);
        stats.chains++;
        stats.stations += route.size();
        for (size_t j = 0; j < route.size(); j++) {
            stats.shifted2 += norm2(route[j] - q[j].p);
        }
        size_t start = 0;
        // Do not render isolated, unresolved fractions of a stream.
        auto flush = [&](size_t end) {
            if (end >= start + 3) {
                for (size_t k = start; k < end; k++) {
                    acrossRoads(route[k], route[k + 1], kind);
                }
                stats.active++;
            }
            start = end + 1;
        };
        for (size_t j = 1; j < route.size(); j++) {
            Point a = route[j - 1], b = route[j];
            double base = rise(q[j - 1].p, q[j].p), up = rise(a, b);
            stats.rise[0] += base;
            stats.rise[1] += up;
            double distance = length(b - a);
            stats.mismatch[0] += base > .2 ? length(q[j].p - q[j - 1].p) : 0.;
            stats.mismatch[1] += up > .2 ? distance : 0.;
            if (up > .20 || h(a) - h(b) < .04 || distance < 2. || std::min(h(a), h(b)) < .2) {
                flush(j - 1);
            }
        }
        flush(route.size() - 1);
    }

    void run(std::string name) {
        std::string base = ".cache/lanes/" + name;
        std::string file = "assets/" + name + ".efh";
        auto path = file.c_str();
        field.load({&path, 1}, 1);
        std::ifstream in(base + ".water");
        out.open(base + "-runoff.tsv");
        baseline.open(base + "-initial.tsv");
        for (auto stream : {&out, &baseline}) {
            *stream << std::fixed << std::setprecision(2);
        }
        int kind, n;
        double accuracy;
        while (in >> kind >> accuracy >> n) {
            if ((kind != 2 && kind != 3) || n < 2 || n > 1000000) {
                throw std::runtime_error("Invalid N50 chain");
            }
            std::vector<Point> points;
            Point prev{};
            for (int j = 0; j < n; j++) {
                Point p;
                if (!(in >> p.x >> p.y)) {
                    throw std::runtime_error("Short N50 chain");
                }
                if (j) {
                    stats.surveyed += length(p - prev);
                }
                prev = p;
                if (!interior(p) || accuracy > 5.) {
                    chain(points, kind);
                    points.clear();
                    continue;
                }
                if (!points.empty()) {
                    if (length(p - points.back()) < .05) {
                        continue;
                    }
                    stats.unwarped += length(p - points.back());
                    emit(baseline, points.back(), p, kind);
                }
                points.push_back(p);
            }
            chain(points, kind);
        }
        out.close();
        baseline.close();
        if (!in.eof() || !baseline || !out || stats.active == 0) {
            throw std::runtime_error("Incomplete runoff record");
        }
        auto &s = stats;
        std::printf("%s: %.2f km total, %.2f km accurate interior, %.2f km retained, %u chains -> "
                    "%u runs\n",
                    name.c_str(), s.surveyed * .001, s.unwarped * .001, s.accepted * .001, s.chains,
                    s.active);
        std::printf(
            "%u stations, RMS transverse shift %.3f m, total uphill %.2f -> %.2f -> %.2f m\n",
            s.stations, std::sqrt(s.shifted2 / s.stations), s.rise[0], s.rise[1], s.keptRise);
        std::printf("Projected sections with >.20 m local climb %.3f -> %.3f -> 0 km\n",
                    s.mismatch[0] * .001, s.mismatch[1] * .001);
        std::printf("Road and trail crossing exclusions %.3f km\n", s.buried * .001);
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::runtime_error("lanes-runoff INPUT_DRY_TABLE");
    }
    auto roads = lanes::read(argv[1]);
    for (auto island : {"fjord", "olden"}) {
        Map{roads}.run(island);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
