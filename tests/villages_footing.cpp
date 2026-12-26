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
    require(code == f.pack(level), "Morph endpoints");
    auto decoded = Footing::unpack(code);
    out.packed = std::max({out.packed, std::abs(f.sill - decoded.sill),
                           std::abs(f.descent[level] - decoded.descent),
                           std::abs(f.tilt[level] - decoded.tilt)});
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
        { require(fit.lower > 0. && fit.upper < .22, "Terminal stair gap"); }
    }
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
