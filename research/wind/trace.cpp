#include "contact.hpp"
#include "contact.hull.hpp"
#include "contact.surface.hpp"
#include "sweep.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 58763u;
    seed = seed * 1664525u + 1013904223u;
    return (seed + .5) / 4294967296.;
}

V3 draw() {
    return {2 * sample() - 1., 2 * sample() - 1., 2 * sample() - 1.};
}

Pilot controls() {
    return {2 * sample() - 1., 2 * sample() - 1., 2 * sample() - 1., 0., sample()};
}

uint16_t code(double z) {
    return uint16_t(std::round((128 + z) * 16));
}

Terrain atlas() {
    const char *map[]{"assets/fjord.efh", "assets/olden.efh",  "assets/skye.efh",
                      "assets/dunes.efh", "assets/canyon.efh", "assets/tundra.efh"};
    Terrain t;
    int count = 0;
    for (auto &path : map) {
        if (!std::filesystem::exists(path)) {
            path = nullptr;
        } else {
            ++count;
        }
    }
    t.load(map, 2, {0x1p28 + .5, -0x1p28 + .25});
    std::printf("Atlas %d × %d · %d populated regions · %zu bytes\n", t.width, t.height, count,
                t.values.size() * sizeof(t.values[0]));
    return t;
}

struct Pair {
    Airframe a, b;

    template <class Test> double largest(double t, Test test) const {
        const auto &h = contact::shell();
        Rotation q = interpolate(a.pose, b.pose, t);
        double value = -1.e6;
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &p = h.pieces[i];
            contact::Hinge hinge(p.joint);
            double angle = std::lerp(hinge.angle(a.actuators), hinge.angle(b.actuators), t);
            Rotation u = spin(hinge.axis * angle);
            V3 offset = hinge.pivot - u * hinge.pivot;
            double boost = std::lerp(a.boost, b.boost, t);
            for (int j = 0; j < p.count; ++j) {
                V3 v = h.vertices[p.vertexStart + j].position();
                value =
                    std::max(value, test(q * wyvern::sweptPoint(offset + u * v, boost, p.joint)));
            }
        }
        return value;
    }

    bool vertexHit(const Terrain &field, double t) const {
        auto centre = a.location + (b.location - a.location) * t;
        return largest(t, [&](V3 p) {
                   return contactHeight(field, centre + p) - centre.z - p.z;
               }) >= 0.;
    }
};

bool wet(const Terrain &field) {
    int count = 0, errors = 0;
    double gap = 0.;
    auto cross = [&](V3 centre, V3 axis) {
        constexpr double step = 125. / 240.;
        for (int sign : {-1, 1}) {
            Airframe a, b;
            a.location = field.origin + centre - axis * (96 * step * sign) + zenith * 2.15;
            for (int i = 0; i < 192; ++i) {
                b = a;
                b.location += axis * (step * sign);
                ++count;
                auto hit = sweepTerrain(field, a, b);
                errors += bool(hit);
                gap = std::max(gap, contactHeight(field, a.location));
                a = b;
            }
            a.location = field.origin + centre - axis * .25 + zenith * 2.15;
            b.location = field.origin + centre + axis * .25 + zenith * 1.85;
            auto hit = sweepTerrain(field, a, b);
            errors += !hit || hit.point.z != 0. || hit.normal.z != 1.;
        }
    };
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x <= 2; ++x) {
            cross({x * regionWidth, (y + .5) * regionWidth}, east);
        }
    }
    for (int y = 0; y <= 3; ++y) {
        for (int x = 0; x < 2; ++x) {
            cross({(x + .5) * regionWidth, y * regionWidth}, north);
        }
    }
    std::printf("Wet margins · %d steps · highest %.3f m · %d errors\n", count, gap, errors);
    return errors == 0;
}

bool planes(Terrain &field) {
    int count = 0, errors = 0;
    double bias = 0., gap = 0., normal = 0.;
    for (int i = 0; i < 120; ++i) {
        int x0 = gridSide, y0 = gridSide * (1 + i % 2);
        V3 grad{double((i * 73 + 1) % 17 - 8) * .375, double((i * 43 + 4) % 19 - 9) * .25, 0};
        V3 n = zenith - grad;
        Point anchor = field.origin + V3{x0 * gridStep, y0 * gridStep, 720.};
        // Build an exactly representable tilted plane across four tiles.
        for (int y = -8; y <= 8; ++y) {
            for (int x = -8; x <= 8; ++x) {
                field.values[(y0 + y) * field.width + x0 + x] =
                    code(720 + gridStep * (x * grad.x + y * grad.y));
            }
        }
        Pair q;
        auto &a = q.a;
        auto &b = q.b;
        a.pose = attitude(pi * sample(), pi * (sample() - .5), pi * sample());
        double angle = i % 10 ? sample() * .0183 : sample() * .95;
        b.pose = a.pose * spin(unit(draw()) * angle);
        a.boost = (i % 2) * 1.;
        b.boost = (i % 3) ? a.boost : (1. - a.boost);
        a.actuators = controls();
        b.actuators = i % 4 ? a.actuators : controls();
        V3 start = draw() * 10.;
        V3 shift = draw() * (i % 12 ? .52 : 35.);
        start.z = shift.z = 0.;
        double expected = .05 + .9 * sample();
        double support = q.largest(expected, [&](V3 p) { return -dot(n, p); });
        // Descent exceeds any possible change in orientation support.
        double drop =
            length(n) * (8 * angle + (i % 4 ? 0. : 2.) + 1.5 * std::abs(a.boost - b.boost)) + .3;
        start.z = dot(grad, start) + support + expected * drop;
        shift.z = dot(grad, shift) - drop;
        a.location = anchor + start;
        b.location = a.location + shift;
        auto hit = sweepTerrain(field, a, b);
        ++count;
        if (!hit) {
            ++errors;
            continue;
        }
        double deviation = std::abs(hit.fraction - expected);
        bias = std::max(bias, deviation);
        gap = std::max(gap, std::abs(dot(n, hit.point - anchor)));
        normal = std::max(normal, length(hit.normal - unit(n)));
        if (deviation > .0003 || hit.fraction > expected + .000001) {
            ++errors;
        }
    }
    std::printf("Slopes across tile seams · %d casts · max fraction error %.4g · "
                "gap %.3g m · normal %.3g · %d errors\n",
                count, bias, gap, normal, errors);
    return errors == 0 && gap < 1.e-6 && normal < 1.e-8;
}

Pair generate(const Terrain &t, double h, int columns = 2, int rows = 3, double speed = 125.) {
    Pair q;
    auto &a = q.a;
    a.location = t.origin + V3{columns * regionWidth * sample(), rows * regionWidth * sample()};
    a.location.z = contactHeight(t, a.location) + h;
    a.pose = attitude(2 * pi * sample(), .15 * sample() - .075, 1.3 * (sample() - .5));
    a.actuators = controls();
    a.boost = speed > 500. ? 1. : 0.;
    q.b = a;
    q.b.location += a.pose * north * (speed / 240.);
    q.b.pose = a.pose * spin(draw() * .0075);
    return q;
}

bool mountains(const Terrain &t, double speed) {
    int hits = 0, seen = 0, miss = 0, errors = 0;
    double gap = 0.;
    constexpr int count = 3000;
    for (int i = 0; i < count; ++i) {
        auto q = generate(t, 1.5 + sample() * 16, 2, 3, speed);
        auto hit = sweepTerrain(t, q.a, q.b);
        for (double f : {0., .5, 1.}) {
            if (q.vertexHit(t, f)) {
                ++seen;
                miss += !hit || hit.fraction > f + 1.e-10;
                break;
            }
        }
        if (!hit) {
            continue;
        }
        ++hits;
        gap = std::max(gap, std::abs(hit.point.z - contactHeight(t, hit.point)));
        errors += std::abs(length(hit.normal) - 1.) > 1.e-10 || hit.normal.z <= 0.;
    }
    std::printf("Survey terrain %.0f m/s · %d casts · %d hits · %d sampled · %d misses · "
                "gap %.4g m · %d normal errors\n",
                speed, count, hits, seen, miss, gap, errors);
    return !miss && !errors && gap < 1.e-5;
}

template <class Generate> void bench(const Terrain &t, const char *label, Generate make) {
    constexpr int n = 512;
    std::array<double, n> us{};
    double sum = 0.;
    int hits = 0;
    for (auto &dt : us) {
        auto q = make();
        auto start = std::chrono::steady_clock::now();
        auto hit = sweepTerrain(t, q.a, q.b);
        dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1.e6;
        hits += bool(hit);
        sum += hit.fraction;
    }
    std::sort(us.begin(), us.end());
    std::printf("%-10s µs median %.3f p95 %.3f p99 %.3f max %.3f · %d hits · %.2f\n", label,
                us[256], us[486], us[506], us.back(), hits, sum);
}
} // namespace

int main(int argc, char **) {
    auto t = atlas();
    if (argc > 1) {
        const auto &h = contact::shell();
        std::printf("Static shell %zu bytes\n", sizeof(h));
        for (auto pair : {std::pair{"air", 5000.},
                          {"100m", 100.},
                          {"25m", 25.},
                          {"15m", 15.},
                          {"5m", 5.},
                          {"3m", 3.}}) {
            bench(t, pair.first, [&] { return generate(t, pair.second, 2, 1); });
        }
        bench(t, "M3 100m", [&] { return generate(t, 100., 2, 1, 1050.); });
        bench(t, "M3 15m", [&] { return generate(t, 15., 2, 1, 1050.); });
        bench(t, "M3 5m", [&] { return generate(t, 5., 2, 1, 1050.); });
        bench(t, "sea 3m", [&] {
            auto q = generate(t, 3.);
            q.a.location.x = q.b.location.x = t.origin.x - 5000.;
            q.a.location.z = q.b.location.z = 3.;
            q.a.pose = q.b.pose = {};
            return q;
        });
        return 0;
    }
    bool coast = wet(t), land = mountains(t, 125.), fast = mountains(t, 1050.), seams = planes(t);
    return !(coast && land && fast && seams);
}
