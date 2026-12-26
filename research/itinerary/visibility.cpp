// Geometric context in the fin camera. Offline diagnostics only.
#include "trial.hpp"
#include "rig.hpp"
#include "terrain-ray.hpp"
#include "air.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
using namespace fly;
using namespace fly::itinerary;

namespace {
// Terrain relative to the tangent plane at the eye (shaders/grid.glsl).
// Over 15 km the quadratic approximation differs by under 0.03 mm.
double distance(const Terrain &f, Point origin, V3 ray, double step) {
    if (!step) {
        return survey::intersect(f, origin, ray);
    }
    double curvature = (ray.x * ray.x + ray.y * ray.y) / (2. * 6371000.);
    auto blocked = [&](double d) {
        Point q = origin + ray * d;
        return q.z + curvature * d * d <= f.ground(q);
    };
    for (double d = step; d <= 15000.; d += step) {
        if (origin.z + ray.z * d > altitude(UINT16_MAX)) {
            break;
        }
        if (!blocked(d)) {
            continue;
        }
        double lo = d - step, hi = d;
        for (int i = 0; i < 8; ++i) {
            double mid = .5 * (lo + hi);
            if (blocked(mid)) {
                hi = mid;
            } else {
                lo = mid;
            }
        }
        return hi;
    }
    return 0.;
}

struct Context {
    std::vector<double> motion;
    int near{}, land{}, water{}, lit{};

    void view(const Terrain &field, const Airframe &a, V3 sun, double step, Mount id,
              const RigStabilizer &rig) {
        AirView craft;
        craft.centre = a.location;
        craft.axes = a.pose.axes();
        constexpr double aspect = 16. / 9;
        auto camera = observe(craft, id, rig, aspect);
        auto lens = camera.lens(aspect);
        // Keep the upper two thirds, largely free of the wings in fin view.
        for (int j = 0; j < 12; ++j) {
            for (int i = 0; i < 32; ++i) {
                V3 ray = lens.ray((i + .5) / 16. - 1, (j + .5) / 9. - 1);
                double d = distance(field, camera.eye, ray, step);
                motion.push_back(d > 0 ? deg(length(cross(a.velocity, ray)) / d) : 0.);
                if (d <= 0) {
                    continue;
                }
                Point p = camera.eye + ray * d;
                p.z = field.ground(p);
                if (p.z <= 0.) {
                    ++water;
                } else {
                    ++land;
                }
                near += d < 1000.;
                lit += distance(field, p + zenith * .5, sun, step) == 0.;
            }
        }
    }

    void print(const Route &r) {
        std::sort(motion.begin(), motion.end());
        auto pct = [&](int n) { return 100. * n / motion.size(); };
        std::printf(" land %.1f%% · sea %.1f%% · near %.1f%% · unshaded %.1f%% · %.2f°/s",
                    pct(land), pct(water), pct(near), 100. * lit / std::max(1, land + water),
                    motion[motion.size() * 9 / 10]);
        // Geometric cloud base and approximate green transmission at the
        // start. Include the same near-ground aerosol as shaders/mist.comp.
        constexpr double range = 5.; // km
        double h = r.offset.z * .001, drop = range * range / (2 * air::radius);
        double loss = air::extinction(h).y + .011 * std::exp(-h / .38);
        if (r.cover > 0) {
            double angle = std::atan2(r.base * .001 - h - drop, range);
            std::printf(" · base %.1f°", deg(angle));
        } else {
            std::printf(" · clear");
        }
        std::printf(" · transmission %.3f\n", std::exp(-range * loss));
    }
};
} // namespace

int main(int argc, char **argv) try {
    double step = 0.;
    Mount mountId = Mount::fin;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--coarse") {
            step = 10.;
        } else if (arg == "--fine") {
            step = 2.5;
        } else if (arg == "--port") {
            mountId = Mount::port;
        } else if (arg == "--starboard") {
            mountId = Mount::starboard;
        } else if (arg == "--cockpit") {
            mountId = Mount::cockpit;
        } else {
            throw std::invalid_argument("Try --fine, --coarse, --port, --starboard or --cockpit");
        }
    }
    for (unsigned id = 0; id < filenames.size(); ++id) {
        Region region = Region(id);
        if (std::none_of(routes.begin(), routes.end(),
                         [&](const Route &r) { return r.region == region; })) {
            continue;
        }
        std::string path = "assets/" + std::string(filenames[id]);
        const char *map = path.c_str();
        Terrain field;
        field.load({&map, 1}, 1, atlasCentre(region));
        for (const Route &r : routes) {
            if (r.region != region) {
                continue;
            }
            Flight f(field, r);
            RigStabilizer rig(f.a.rates);
            Context c;
            for (int i = 0; i <= 6; ++i) {
                while (f.tick < i * 10 * Timeline::hz) {
                    f.step();
                    rig.advance(f.a.rates);
                }
                c.view(field, f.a, r.sun(), step, mountId, rig);
            }
            std::printf("%-20.*s", int(r.name.size()), r.name.data());
            c.print(r);
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
