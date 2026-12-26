#include "views.hpp"
#include "villages_footing.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
using namespace fly;
using namespace fly::village;

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

struct Relief {
    const Terrain &field;
    const ContactLakes &lakes;

    double operator()(Point p, double step) const {
        double x = (p.x - field.origin.x) / gridStep, y = (p.y - field.origin.y) / gridStep;
        auto cell = erosion::detail::read(field, int(x), int(y), 0., {});
        cell.protectedMask |= lakes.guard(int(x), int(y));
        return std::max(0., cell.ground(x - int(x), y - int(y), step).height);
    }
};

// Rebuild the four subcells of the terrain vertex shader around a sample.
// Each source vertex has its own distance to the eye. Test the displaced
// triangles by barycentric containment, independently of the three static fits.
double morphed(const Relief &ground, Point p, Point eye, double step, double range) {
    auto &field = ground.field;
    double x = (p.x - field.origin.x) / gridStep, y = (p.y - field.origin.y) / gridStep;
    double west = std::floor(x / (step * 2)) * step * 2,
           south = std::floor(y / (step * 2)) * step * 2;
    auto cell = erosion::detail::read(field, int(west), int(south), 0., {});
    cell.protectedMask |= ground.lakes.guard(int(west), int(south));
    V3 node[3][3];
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            double u = west + i * step, v = south + j * step;
            double dx = field.origin.x + u * gridStep - eye.x,
                   dy = field.origin.y + v * gridStep - eye.y;
            double t = std::clamp((std::sqrt(dx * dx + dy * dy) / range - .75) / .2498, 0., 1.);
            t *= t * (3. - 2. * t);
            u -= (i & 1) * step * t;
            v -= (j & 1) * step * t;
            node[j][i] = {u - x, v - y, cell.sample(u - int(west), v - int(south))};
        }
    }
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 2; i++) {
            for (int h = 0; h < 2; h++) {
                auto a = node[j][i], b = h ? node[j + 1][i] : node[j][i + 1],
                     c = node[j + 1][i + 1];
                auto ab = b - a, ac = c - a;
                double det = ab.x * ac.y - ab.y * ac.x;
                if (std::abs(det) < 1.e-13) {
                    continue;
                }
                double f = (ac.x * a.y - ac.y * a.x) / det, g = (ab.y * a.x - ab.x * a.y) / det;
                if (f >= -1.e-8 && g >= -1.e-8 && f + g <= 1. + 1.e-8) {
                    return std::max(0., a.z + f * ab.z + g * ac.z);
                }
            }
        }
    }
    throw std::runtime_error("Morphed cell has a gap");
}

void transitions(const Relief &ground, const std::vector<Roof> &roofs) {
    struct Error {
        double low = 1e9, high = -1e9, sum = 0;
        int n = 0, large = 0, buried = 0;

        void add(double d) {
            low = std::min(low, d);
            high = std::max(high, d);
            large += d > .2;
            buried += d < 0;
            sum += (d - .085) * (d - .085);
            ++n;
        }
    };

    for (int level = 0; level < 2; level++) {
        Error direct, weighted;
        double step = level ? .5 : .25, range = step * gridStep * 206.;
        for (auto q : roofs) {
            if ((q.use != village::Use::home && q.use != village::Use::cabin) || q.length < 22 ||
                q.eave < 32) {
                continue;
            }
            Point p{q.east / 64., q.north / 64., 0};
            double angle = q.turn * pi / 32768.;
            V3 u{std::round(std::cos(angle) * 32767) / 32767.,
                 std::round(std::sin(angle) * 32767) / 32767., 0},
                v = cross(zenith, u);
            auto fit = footing(ground.field, &ground.lakes, p, u, v, q.length * .125,
                               q.width * .125, q.eave / 16., q.use);
            auto near = Footing::unpack(fit.pack());
            Point toe = p - v * (q.width * .125 + 2.442);
            for (int j = 1; j <= 9; j++) {
                double phase = .75 + j * .025;
                auto current =
                    Footing::unpack(Footing::blend(fit.pack(), fit.levels(), phase * (1 << level)));
                for (auto direction : {east, north, -east, -north}) {
                    auto eye = toe + direction * (phase * range);
                    for (int i = -2; i <= 2; i++) {
                        double x = i * .5;
                        double z = morphed(ground, toe + u * (.715 * x), eye, step, range);
                        direct.add(fit.anchor + near.sill - near.descent + x * near.tilt - z);
                        weighted.add(fit.anchor + current.sill - current.descent +
                                     x * current.tilt - z);
                    }
                }
            }
        }
        for (auto e : {direct, weighted}) {
            printf("%.2f morph, %d samples, range %.3f..%.3f m, RMS %.4f, %d buried %d high\n",
                   step, e.n, e.low, e.high, std::sqrt(e.sum / e.n), e.buried, e.large);
        }
        require(weighted.sum < direct.sum && weighted.buried == 0 && weighted.large == 0,
                "Unstable terrain morph");
    }
}

struct Fit {
    int clipped = 0, large = 0;
    double worst = 0, drop = 0;

    void record(double intrude, double above) {
        clipped += intrude > 0;
        large += above > .2;
        worst = std::max(worst, intrude);
        drop = std::max(drop, above);
    }
};

struct Results {
    Fit before, after;
    int houses = 0, landings = 0, service = 0;
    double wall = 1e9, skirt = 1e9, landing = 1e9, lower = 1e9, upper = -1e9, clear = 1e9,
           contact = 1e9;
    double packed = 0;
    int count = 0, treads = 0;
};

void probe(const Relief &ground, Roof q, double step, Results &out) {
    Point p{q.east / 64., q.north / 64., 0};
    double turn = q.turn * pi / 32768.;
    auto pack = [](double t) { return std::round(t * 32767) / 32767.; };
    V3 u{pack(std::cos(turn)), pack(std::sin(turn)), 0}, v = cross(zenith, u);
    double a = q.length * .125, b = q.width * .125, e = q.eave / 16.;
    auto f = footing(ground.field, &ground.lakes, p, u, v, a, b, e, q.use);
    int level = step == .25 ? 0 : step == .5 ? 1 : 2;
    uint32_t code = Footing::blend(f.pack(), f.levels(), step * 2.2);
    require(code == f.pack(level * Footing::intervals), "Morph endpoints");
    auto decoded = Footing::unpack(code);
    out.packed = std::max({out.packed, std::abs(f.sill - decoded.sill),
                           std::abs(f.descent[level * Footing::intervals] - decoded.descent),
                           std::abs(f.tilt[level * Footing::intervals] - decoded.tilt)});
    double base = f.anchor, sill = decoded.sill + base, bottom = base - decoded.skirt;
    ++out.houses;
    auto h = [&](double x, double y) {
        ++out.count;
        double z = ground(p + u * x + v * y, step);
        out.skirt = std::min(out.skirt, z - bottom);
        return z;
    };
    double old = ground.field.ground(p);
    for (int i = -2; i <= 2; i++) {
        for (int j = -2; j <= 2; j++) {
            old = std::max(
                old, ground.field.ground(p + u * ((a - .29) * i * .5) + v * ((b - .29) * j * .5)) +
                         .9 - e);
        }
    }
    for (int i = -8; i <= 8; i++) {
        for (int j = -8; j <= 8; j++) {
            out.wall = std::min(out.wall, base + e - h((a - .29) * i / 8., (b - .29) * j / 8.));
        }
    }
    bool dwelling = q.use == village::Use::home || q.use == village::Use::cabin;
    if (!dwelling) {
        ++out.service;
        for (int i = -8; i <= 8; i++) {
            out.contact =
                std::min(out.contact, h(a - .29, std::min(2.1, (b - .29) * .78) * i / 8.) - sill);
        }
    }
    if (!dwelling || a < 2.64 || e < 1.97) {
        return;
    }
    ++out.landings;
    out.clear = std::min(out.clear, base + e - sill);
    double highest = -1e9;
    for (int i = -16; i <= 16; i++) {
        for (int j = 0; j <= 16; j++) {
            highest = std::max(highest, h(1.28 * i / 16., -b + .33 - 1.38 * j / 16.));
        }
    }
    out.landing = std::min(out.landing, sill - highest);
    double toe = h(0, -b - 2.442);
    out.before.record(highest - old - .175, old - .905 - toe);
    out.after.record(highest - sill, sill - decoded.descent - toe);
    for (int i = -16; i <= 16; i++) {
        double t = i / 16.;
        double bottomGap = sill - decoded.descent + t * decoded.tilt - h(.715 * t, -b - 2.442);
        out.lower = std::min(out.lower, bottomGap);
        out.upper = std::max(out.upper, bottomGap);
    }
    int steps = decoded.treads;
    for (int i = 1; i <= steps; i++) {
        double ratio = i / double(steps);
        double front = sill - ratio * decoded.descent;
        double land = h(0, -b - 1.05 - ratio * 1.392);
        out.treads += front < land;
    }
}
} // namespace

int main(int argc, char **) try {
    auto view = reference("olden");
    Terrain field;
    field.load({&view.map, 1}, 1);
    resident::Runs runs;
    std::vector<Lake> bodies;
    runs.find(field, bodies);
    ContactLakes lakes;
    lakes.assign(field, runs.spans);
    std::ifstream in("assets/olden.efb", std::ios::binary);
    Header head;
    require(bool(in.read(reinterpret_cast<char *>(&head), sizeof(head))) && head.count == 120,
            "Invalid Olden header");
    std::vector<Roof> houses(head.count);
    require(bool(in.read(reinterpret_cast<char *>(houses.data()), sizeof(Roof) * head.count)),
            "Invalid roof records");
    for (double step : {.25, .5, 1.}) {
        Results fit;
        for (auto q : houses) {
            probe({field, lakes}, q, step, fit);
        }
        printf("%.2f source cells, %d houses, %d landings, %d service openings. %d probes.\n", step,
               fit.houses, fit.landings, fit.service, fit.count);
        printf("Minimum wall %.3f, skirt %.3f, deck %.3f, headroom %.3f, service %.3f, max "
               "quantization %.4f m\n",
               fit.wall, fit.skirt, fit.landing, fit.clear, fit.contact, fit.packed);
        printf("Landing clips %d to %d, worst %.3f to %.3f m. Last step >.2 m above centre %d to "
               "%d, worst %.3f to %.3f m. Across tread %.3f .. %.3f, %d hidden\n",
               fit.before.clipped, fit.after.clipped, fit.before.worst, fit.after.worst,
               fit.before.large, fit.after.large, fit.before.drop, fit.after.drop, fit.lower,
               fit.upper, fit.treads);
        require(fit.wall > .898 && fit.skirt > .28 && fit.landing > .075 && fit.clear > 1.92,
                "Ground contact failure");
        require(fit.packed < .008 && fit.contact > .02, "Footing coding mismatch");
        require(fit.lower > 0. && fit.upper < .20 && !fit.treads, "Terminal stair gap");
    }
    transitions({field, lakes}, houses);
    if (argc > 1) {
        std::array<double, 21> times{};
        uint32_t sum = 0;
        for (double &ms : times) {
            auto begin = std::chrono::steady_clock::now();
            for (auto q : houses) {
                V3 u{std::cos(q.turn * pi / 32768.), std::sin(q.turn * pi / 32768.), 0};
                auto c =
                    footing(field, &lakes, {q.east / 64., q.north / 64., 0}, u, cross(zenith, u),
                            q.length * .125, q.width * .125, q.eave / 16., q.use);
                sum += c.pack();
            }
            ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin)
                     .count();
        }
        std::sort(times.begin(), times.end());
        printf("120 supports, median %.4f ms p95 %.4f ms over 21 repeats, checksum %u\n", times[10],
               times[19], sum);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
