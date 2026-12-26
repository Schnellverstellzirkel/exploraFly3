// Fit plausible courtyard access paths using doorway axes, 1 m DTM and DOM,
// the fused terrain, observed trees and field use. See README.md for sources.
#include "terrain.hpp"
#include "villages_data.hpp"
#include "../../tools/survey-input.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <queue>
#include <stdexcept>
#include <vector>

using namespace fly;
using village::Use;

namespace {
constexpr int N = source::N;
constexpr V3 corner{2800., 1000., 0.};
constexpr double pitch = .68;
constexpr double limit = 80.;
constexpr std::array<V3, 16> dirs{{{1, 0},
                                   {2, 1},
                                   {1, 1},
                                   {1, 2},
                                   {0, 1},
                                   {-1, 2},
                                   {-1, 1},
                                   {-2, 1},
                                   {-1, 0},
                                   {-2, -1},
                                   {-1, -1},
                                   {-1, -2},
                                   {0, -1},
                                   {1, -2},
                                   {1, -1},
                                   {2, -1}}};

struct Stroke {
    V3 a, b;
    double r;

    double distance(V3 p) const {
        V3 v = b - a;
        auto t = std::clamp(dot(p - a, v) / std::max(.000001, norm2(v)), 0., 1.);
        return length(p - a - v * t) - r;
    }
};

struct Route {
    Stroke stroke;
    bool walking;
    bool branch;
};

struct Reserve {
    V3 p, axis;
    double a, b, extra;

    double distance(V3 q) const {
        auto d = q - p;
        double x = std::abs(dot(d, axis)) - a;
        double y = std::abs(dot(d, cross(zenith, axis))) - b;
        return std::sqrt(std::max(0., x) * std::max(0., x) + std::max(0., y) * std::max(0., y)) +
               std::min(0., std::max(x, y)) - extra;
    }
};

struct Trunk {
    V3 p;
    double radius;
};

struct Opening {
    int id, type;
    V3 wall, normal, toe;
    double width;
    Use use;
    double d0{1e6};

    bool vehicle() const { return (use == Use::barn || use == Use::store) && width >= 2.; }
};

struct World {
    source::Canopy survey;
    Terrain field;
    std::vector<uint8_t> pasture;
    std::vector<Opening> openings;
    std::vector<Route> lines;
    std::vector<Stroke> barriers;
    std::vector<Reserve> boxes;
    static constexpr int bins = N / 8;
    std::vector<std::vector<Trunk>> trees;

    void load() {
        const char *file = "assets/olden.efh";
        field.load({&file, 1}, 1);
        pasture.resize(N * N);
        std::ifstream farms(".cache/plots/farms.bin", std::ios::binary);
        if (!farms.read(reinterpret_cast<char *>(pasture.data()), pasture.size())) {
            throw std::runtime_error("Missing field measurements");
        }
        std::ifstream lanes(".cache/lanes/olden-bridge.tsv");
        Stroke s{};
        std::string kind;
        while (lanes >> s.a.x >> s.a.y >> s.b.x >> s.b.y >> s.r >> kind) {
            s.r *= .5;
            if (std::max(std::abs(s.a.x - 4800.), std::abs(s.a.y - 3050.)) < 2300.) {
                lines.push_back({s, kind == "walk" || kind == "trail", false});
            }
        }
        if (!lanes.eof() || lines.empty()) {
            throw std::runtime_error("No road network");
        }
        std::ifstream rails(".cache/lanes/low/barriers.tsv");
        int id, n, k, l;
        double spacing;
        while (rails >> id >> kind >> spacing >> k >> l >> n) {
            V3 a, b;
            if (!(rails >> a.x >> a.y)) {
                throw std::runtime_error("Missing rail");
            }
            for (int i = 1; i < n; i++) {
                if (!(rails >> b.x >> b.y)) {
                    throw std::runtime_error("Short barrier");
                }
                barriers.push_back({a, b, .46});
                a = b;
            }
        }
        if (!rails.eof() || barriers.empty()) {
            throw std::runtime_error("No roadside barriers");
        }
        std::ifstream roofs("assets/olden.efb", std::ios::binary);
        village::Header hdr;
        if (!roofs.read(reinterpret_cast<char *>(&hdr), sizeof hdr) || hdr.count > 65536) {
            throw std::runtime_error("Missing roofs");
        }
        std::ifstream entries(".cache/villages/access.tsv");
        for (unsigned j = 0; j < hdr.count; j++) {
            village::Roof r;
            Opening o{};
            if (!roofs.read(reinterpret_cast<char *>(&r), sizeof r) || !r.valid() ||
                !(entries >> o.id >> o.type >> o.wall.x >> o.wall.y >> o.normal.x >> o.normal.y >>
                  o.toe.x >> o.toe.y >> o.width) ||
                o.id != int(j) + 1) {
                throw std::runtime_error("Inconsistent doorway data");
            }
            o.use = r.use;
            openings.push_back(o);
            double a = r.turn * (2. * std::acos(-1.) / 65536.);
            boxes.push_back({V3{r.east / 64., r.north / 64.}, V3{std::cos(a), std::sin(a)},
                             r.length * .125, r.width * .125, .26});
        }
        std::ifstream obstacles(".cache/villages/entry.tsv");
        double x, y, angle, a, b;
        while (obstacles >> x >> y >> angle >> a >> b >> k) {
            if (!k) {
                boxes.push_back(
                    {V3{x, y}, V3{std::cos(angle), std::sin(angle)}, .5 * a, .5 * b, .14});
            }
        }
        if (!obstacles.eof()) {
            throw std::runtime_error("Missing steps");
        }
        trees.resize(bins * bins);
        std::ifstream canopy(".cache/crowns/olden.tsv");
        double z, r, t;
        unsigned total = 0;
        while (canopy >> x >> y >> z >> r >> t) {
            int u = int((x - corner.x) / 8), v = int((y - corner.y) / 8);
            if (u >= 0 && u < bins && v >= 0 && v < bins) {
                trees[v * bins + u].push_back({V3{x, y}, t + .56});
                ++total;
            }
        }
        if (!canopy.eof() || !total) {
            throw std::runtime_error("Missing canopy");
        }
        std::fprintf(stderr,
                     "%zu entries, %zu roof or step reserves, %zu road strokes, %zu rail strokes, "
                     "%u trees\n",
                     openings.size(), boxes.size(), lines.size(), barriers.size(), total);
    }

    double height(V3 p) const { return field.elevation(p.x, p.y); }

    double nearest(V3 p, bool vehicle) const {
        double d = 1e6;
        for (auto &hit : lines) {
            if (!vehicle || !hit.walking) {
                d = std::min(d, hit.stroke.distance(p));
            }
        }
        return d;
    }

    double distanceTrees(V3 p) const {
        auto q = p - corner;
        double gap = 7.;
        for (int v = std::max(0, int((q.y - 5.) / 8)); v <= std::min(bins - 1, int((q.y + 5.) / 8));
             v++) {
            for (int u = std::max(0, int((q.x - 5.) / 8));
                 u <= std::min(bins - 1, int((q.x + 5.) / 8)); u++) {
                for (auto &t : trees[v * bins + u]) {
                    gap = std::min(gap, length(t.p - p) - t.radius);
                }
            }
        }
        return gap;
    }
};

struct Search {
    const World &world;
    const Opening &opening;
    double radius;
    bool vehicle;
    V3 start;
    std::vector<Reserve> boxes;
    std::vector<Stroke> rails;
    std::vector<Route> targets;
    int side, half;

    struct Node {
        double g = 1.e30, h = 1.e30;
        int previous = -1, heading = 0;
        double z, dx, dy, cost, gap;
        bool seen = false;
    };

    struct Step {
        int node;
        double score;

        bool operator<(const Step &b) const { return score > b.score; }
    };

    std::vector<Node> nodes;

    Search(const World &w, const Opening &o, double width, bool drive, double nearest)
        : world(w), opening(o), radius(.5 * width), vehicle(drive),
          start(o.toe + o.normal * (radius + .18)) {
        half = int(std::ceil(std::min(88., std::max(13., nearest * 1.35 + 11.)) / pitch));
        side = 2 * half + 1;
        double range = half * pitch * 1.42 + 7.;
        for (size_t i = 0; i < world.boxes.size(); i++) {
            auto box = world.boxes[i];
            if (box.distance(start) > range) {
                continue;
            }
            if (i + 1 == size_t(o.id)) {
                box.extra = .105;
            }
            boxes.push_back(box);
        }
        for (auto &bar : world.barriers) {
            if (bar.distance(start) < range) {
                rails.push_back(bar);
            }
        }
        for (auto &line : world.lines) {
            if ((!drive || !line.walking) && line.stroke.distance(start) < range) {
                targets.push_back(line);
            }
        }
        nodes.resize(side * side);
    }

    V3 point(int i) const {
        int x = i % side - half, y = i / side - half;
        return start +
               (opening.normal * double(x) + cross(zenith, opening.normal) * double(y)) * pitch;
    }

    double clear(V3 p) const {
        double gap = world.distanceTrees(p);
        for (auto &box : boxes) {
            gap = std::min(gap, box.distance(p));
        }
        for (auto &bar : rails) {
            gap = std::min(gap, bar.distance(p));
        }
        return gap - radius;
    }

    bool free(V3 p, double slack = 0.) const { return world.height(p) > .36 && clear(p) >= slack; }

    void evaluate(int i) {
        V3 p = point(i);
        auto &q = nodes[i];
        q.h = 1.e29;
        q.gap = 1.e30;
        double c = clear(p);
        auto s = p - corner;
        int x = int(s.x), y = int(s.y), k = x + y * N;
        if (c < .0 || x < 3 || x >= N - 3 || y < 3 || y >= N - 3 || world.height(p) < .40) {
            return;
        }
        auto &dtm = world.survey.ground;
        auto &cover = world.survey.cover;
        q.z = world.height(p);
        q.dx = .25 * (dtm[k + 2] - dtm[k - 2]);
        q.dy = .25 * (dtm[k + 2 * N] - dtm[k - 2 * N]);
        double curvature =
            .25 * std::abs(dtm[k - 1] + dtm[k + 1] + dtm[k + N] + dtm[k - N] - 4. * dtm[k]);
        double area = world.pasture[k] / 255.;
        double canopy =
            .44 * cover[k] + .14 * (cover[k - 1] + cover[k + 1] + cover[k + N] + cover[k - N]);
        q.cost = 1. + std::min(1.8, curvature * 4.) + .24 / (.35 + c) +
                 (vehicle ? 1.4 : 1.9) * area + .58 * std::min(3., canopy);
        q.h = 1.e28;
        for (auto &l : targets) {
            double gap = l.stroke.distance(p);
            if (gap < q.gap) {
                q.gap = gap;
            }
            q.h = std::min(q.h, std::max(0., gap) - (l.branch ? .4 : 0.));
        }
    }

    bool visible(V3 a, V3 b, double margin) const {
        double d = length(b - a);
        int n = std::max(1, int(std::ceil(d / .18)));
        double z = world.height(a);
        for (int i = 1; i <= n; i++) {
            V3 p = a + (b - a) * (double(i) / n);
            if (!free(p, margin)) {
                return false;
            }
            double m = world.height(p);
            if (std::abs(m - z) > (vehicle ? .26 : .48) * d / n) {
                return false;
            }
            z = m;
        }
        return true;
    }

    bool solve(std::vector<V3> &path) {
        if (targets.empty() || !free(start)) {
            return false;
        }
        int initial = half * side + half;
        evaluate(initial);
        if (nodes[initial].h >= 1.e28) {
            return false;
        }
        if (nodes[initial].gap <= .05) {
            return true;
        }
        nodes[initial].g = 0;
        std::priority_queue<Step> work;
        work.push({initial, nodes[initial].h});
        double upper = std::min(245., nodes[initial].h * 4. + 24.);
        while (!work.empty()) {
            auto step = work.top();
            work.pop();
            if (step.score > upper) {
                break;
            }
            int k = step.node;
            auto &q = nodes[k];
            if (q.seen) {
                continue;
            }
            q.seen = true;
            auto p = point(k);
            if (q.gap <= .0 && k != initial) {
                for (int j = k; j >= 0; j = nodes[j].previous) {
                    path.push_back(point(j));
                }
                std::reverse(path.begin(), path.end());
                smooth(path);
                double l = 0.;
                for (size_t j = 1; j < path.size(); j++) {
                    if (!visible(path[j - 1], path[j], -.008)) {
                        path.clear();
                        return false;
                    }
                    l += length(path[j] - path[j - 1]);
                }
                if (l > std::min(95., nodes[initial].h * 2.35 + 16.)) {
                    path.clear();
                    return false;
                }
                return true;
            }
            int u = k % side, v = k / side;
            V3 prior = unit(dirs[q.heading]);
            for (int h = 0; h < 16; h++) {
                auto a = dirs[h];
                int x = u + int(a.x), y = v + int(a.y);
                if (x < 0 || y < 0 || x >= side || y >= side) {
                    continue;
                }
                int j = y * side + x;
                auto &r = nodes[j];
                if (r.seen) {
                    continue;
                }
                double len = length(a) * pitch;
                double cosine = dot(unit(a), prior);
                if ((k == initial && cosine < .87) || cosine < (vehicle ? .66 : .43)) {
                    continue;
                }
                if (r.h > 1.e29) {
                    evaluate(j);
                }
                if (r.h >= 1.e28) {
                    continue;
                }
                double grade = (r.z - q.z) / len;
                if (std::abs(grade) > (vehicle ? .235 : .45)) {
                    continue;
                }
                auto delta = point(j) - p;
                auto along = delta / len;
                double crossfall = std::min(.6, std::abs(along.y * r.dx - along.x * r.dy));
                double cost = .5 * (q.cost + r.cost) + (vehicle ? 32. : 8.) * grade * grade +
                              (vehicle ? 11. : 3.) * crossfall * crossfall;
                double g = q.g + len * cost + (vehicle ? 4.7 : 1.85) * (1. - cosine);
                if (g >= r.g || g + r.h > upper || !free(p + delta * .5)) {
                    continue;
                }
                r.g = g;
                r.previous = k;
                r.heading = h;
                work.push({j, g + r.h});
            }
        }
        return false;
    }

    void smooth(std::vector<V3> &path) const {
        for (int it = 0; it < 4; it++) {
            auto prior = path;
            for (size_t i = 1; i + 1 < path.size(); i++) {
                V3 p = prior[i] * .5 + (prior[i - 1] + prior[i + 1]) * .25;
                if (free(p, .035) && visible(path[i - 1], p, .005) &&
                    visible(p, prior[i + 1], .005)) {
                    path[i] = p;
                }
            }
        }
        std::vector<V3> compact{path.front()};
        for (size_t i = 0; i + 1 < path.size();) {
            size_t last = i + 1;
            for (size_t j = i + 2; j < path.size(); j++) {
                Stroke s{path[i], path[j], .17};
                double d = 0.;
                for (size_t k = i + 1; k < j; k++) {
                    d = std::max(d, s.distance(path[k]));
                }
                if (d > 0. || length(path[i] - path[j]) > 14. || !visible(path[i], path[j], .008)) {
                    break;
                }
                last = j;
            }
            compact.push_back(path[last]);
            i = last;
        }
        path.swap(compact);
    }
};
} // namespace

int main() try {
    TIFFSetWarningHandler(nullptr);
    World w;
    w.load();
    for (auto &o : w.openings) {
        o.d0 = w.nearest(o.toe, o.vehicle());
    }
    std::stable_sort(w.openings.begin(), w.openings.end(), [](auto &a, auto &b) {
        return a.vehicle() != b.vehicle() ? a.vehicle() : a.d0 < b.d0;
    });
    std::ofstream out(".cache/lanes/driveways.tsv");
    std::ofstream log(".cache/lanes/low/routes.tsv");
    out << std::fixed << std::setprecision(3);
    std::array<int, 5> stats{};
    std::array<double, 2> distance{};
    unsigned links = 0;
    for (auto &o : w.openings) {
        double near = w.nearest(o.toe, o.vehicle());
        int state = 0;
        double len = 0., width = 0.;
        bool drive = o.vehicle();
        std::vector<V3> path;
        for (int mode = 0; mode < (o.vehicle() ? 2 : 1); mode++) {
            if (o.use == Use::boat) {
                break;
            }
            drive = o.vehicle() && mode == 0;
            near = w.nearest(o.toe, drive);
            width = drive ? std::clamp(.79 * o.width, 2.1, 3.10) : o.vehicle() ? 1.35 : 1.15;
            width = .05 * std::round(width * 20.);
            if (near < .48) {
                state = 1;
                break;
            }
            if (near > limit) {
                state = 0;
                continue;
            }
            Search s(w, o, width, drive, near);
            if (!s.solve(path)) {
                state = 2;
                continue;
            }
            if (path.empty()) {
                state = 1;
                break;
            }
            state = drive ? 4 : 3;
            for (size_t j = 1; j < path.size(); j++) {
                auto p = path[j - 1], q = path[j];
                len += length(p - q);
                out << p.x << '\t' << p.y << '\t' << q.x << '\t' << q.y << '\t' << width << '\t'
                    << (drive ? "gravel" : "trail") << '\n';
                w.lines.push_back({{p, q, width * .5}, !drive, true});
                links++;
            }
            distance[drive] += len;
            break;
        }
        stats[state]++;
        log << o.id << '\t' << o.type << '\t' << state << '\t' << o.d0 << '\t' << near << '\t'
            << width << '\t' << len << '\n';
    }
    out.close();
    log.close();
    if (!out || !log || !links) {
        throw std::runtime_error("Invalid access output");
    }
    std::printf(
        "Remote/boat %d adjacent %d blocked %d walk %d (%.1fm) drive %d (%.1fm), %u links\n",
        stats[0], stats[1], stats[2], stats[3], distance[0], stats[4], distance[1], links);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
