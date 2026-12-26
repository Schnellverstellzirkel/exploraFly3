#include "contact.hpp"
#include "contact.lakes.hpp"
#include "timeline.hpp"
#include "wind.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 977514u;
    seed = 1664525u * seed + 1013904223u;
    return (seed + .5) / 4294967296.;
}

struct Trial {
    Airframe before;
    Impact hit;
    double heading{};
};

Trial crash(const Terrain &t, ContactSurface surface, int id) {
    for (int tries = 0;; ++tries) {
        Point p = t.origin + V3{(id % 3 + .1 + .8 * sample()) * regionWidth,
                                ((id / 3) % 2 + .1 + .8 * sample()) * regionWidth};
        p.z = contactHeight(t, p, surface);
        if (p.z <= 0. && tries < 6 && id % 7) {
            continue;
        }
        V3 slope = t.gradient(p.x, p.y);
        double heading = id % 2 ? std::atan2(slope.x, slope.y) : 2 * pi * sample() - pi;
        double angle = -rad(6. + sample() * 70.);
        Airframe a;
        a.pose = attitude(heading, angle, (2 * sample() - 1.) * pi);
        a.location = p + zenith * (3. + sample() * 3.);
        a.boost = 1.;
        a.velocity = a.pose * north * 1050.;
        auto b = a;
        b.location += a.velocity * Timeline::step;
        auto hit = sweepTerrain(t, a, b, surface);
        if (hit) {
            return {a, hit, heading};
        }
    }
}

struct Stats {
    int accepted = 0, same = 0, climb = 0, offset = 0, high = 0, failed = 0;
    double closest = 1.e6, highest = 0., maxMove = 0., minAltitude = 1.e6;
    double minFlight = 1.e6;

    void add(const Terrain &field, ContactSurface surface, const Trial &q, const Recovery &r,
             bool fly) {
        double base = contactHeight(field, q.hit.point, surface);
        auto d = r.point - q.hit.point;
        double shift = std::hypot(d.x, d.y), height = r.point.z - base;
        maxMove = std::max(maxMove, shift);
        highest = std::max(highest, height);
        minAltitude = std::min(minAltitude, height);
        ++accepted;
        same += std::abs(std::remainder(r.yaw - q.heading, 2 * pi)) < 1.e-9;
        climb += r.slope > 0.;
        offset += shift > 1.e-7;
        high += height > 350.01;
        if (!fly) {
            return;
        }
        Wind wind;
        double epoch = sample() * 24000.;
        wind.sun = orientation(2 * pi * sample(), rad(10. + 60 * sample())).forward;
        auto a = launch(r.point, r.yaw, r.slope, 0., 125., wind.sample(field, r.point, epoch));
        for (int i = 0; i < 10 * Timeline::hz; ++i) {
            double dt = Timeline::step;
            auto before = a;
            auto air =
                wind.sample(field, a.location + a.velocity * (.5 * dt), epoch + (i + .5) * dt);
            integrate(a, {}, air, dt);
            double clearance = a.location.z - contactHeight(field, a.location, surface);
            if (i < 8 * Timeline::hz) {
                closest = std::min(closest, clearance);
            }
            minFlight = std::min(minFlight, clearance);
            if (sweepTerrain(field, before, a, surface)) {
                if (i < 8 * Timeline::hz) {
                    ++failed;
                }
                break;
            }
        }
    }

    void show() const {
        std::printf("%d sites · same heading %d · climbing %d · relocated %d · above 350 m %d\n",
                    accepted, same, climb, offset, high);
        std::printf("Height above strike %.2f – %.2f m · maximum move %.3f m\n", minAltitude,
                    highest, maxMove);
        if (closest < 1.e5) {
            std::printf("8 s min %.3f m, %d collisions · 10 s min %.3f m\n", closest, failed,
                        minFlight);
        }
    }
};
} // namespace

int main(int argc, char **) {
    const char *map[]{"assets/skye.efh",   "assets/olden.efh", "assets/canyon.efh",
                      "assets/tundra.efh", "assets/fjord.efh", "assets/dunes.efh"};
    for (auto &path : map) {
        if (!std::filesystem::exists(path)) {
            path = nullptr;
        }
    }
    Terrain t;
    t.load(map, 3, {0x1p28 + .5, -0x1p28 - .5});
    std::vector<Lake> lakes;
    resident::Runs runs;
    ContactLakes guard;
    runs.find(t, lakes);
    guard.assign(t, runs.spans);
    ContactSurface surface{&guard};
    std::array<double, 1024> us{};
    Stats stats;
    int count = argc > 1 ? int(us.size()) : 192;
    for (int i = 0; i < count; ++i) {
        auto q = crash(t, surface, i);
        auto start = std::chrono::steady_clock::now();
        auto r = safeRecovery(t, q.before, q.hit, surface);
        us[i] =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1.e6;
        stats.add(t, surface, q, r, argc == 1);
    }
    stats.show();
    if (argc > 1) {
        std::sort(us.begin(), us.end());
        std::printf("Recovery µs median %.3f p95 %.3f p99 %.3f max %.3f\n", us[512], us[972],
                    us[1013], us.back());
    }
    return stats.failed || stats.minAltitude < 249.99 || stats.maxMove > 64.01;
}
