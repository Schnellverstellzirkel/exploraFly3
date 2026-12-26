#include "flight.hpp"
#include "wind.hpp"
#include "timeline.hpp"
#include <cstdio>

using namespace fly;

namespace {
// Fixed local survey locations. The in-game itinerary can evolve separately.
struct Route {
    const char *name, *asset;
    Point start;
    double heading, slope, bank, sun, elevation;
    int seconds;
};

constexpr Route routes[]{
    {"Ocean", nullptr, {32500, 32800, 24}, 46, 0, 0, 238, 25, 30},
    {"Fjord skim", "assets/fjord.efh", {-4400, 9230, 59}, 113, 0, 0, 175, 19, 16},
    {"Fjord bank", "assets/fjord.efh", {-3330, 9190, 90}, 159.2, 0, -21.1, 235.8, 31.8, 30},
    {"Oldedalen",
     "assets/olden.efh",
     {5009.4529, 5600.4988, 985.7964},
     184.782,
     -2,
     -1.5,
     193.1,
     51.4,
     30},
    {"Oldevatnet", "assets/olden.efh", {5130, -3170, 120}, 335.15, 0, 10.8, 203.4, 48.6, 30},
    {"Skye", "assets/skye.efh", {7510, -1820, 545}, 337, 0, -1.5, 108.8, 27.1, 30},
};

struct Stats {
    std::vector<double> samples;
    double sum2{};

    void add(double v) {
        samples.push_back(std::abs(v));
        sum2 += v * v;
    }

    void print(const char *label) {
        std::sort(samples.begin(), samples.end());
        auto n = samples.size();
        std::printf("  %-23s rms %8.4f, p99 %8.4f, max %8.4f\n", label, std::sqrt(sum2 / n),
                    samples[n * 99 / 100], samples.back());
    }
};

enum class Query { start, mid, end };

Airframe run(const Terrain &t, const Route &route, double start, int hz, Query query, bool report) {
    Wind w;
    w.sun = orientation(rad(route.sun), rad(route.elevation)).forward;
    auto a = launch(route.start, rad(route.heading), rad(route.slope), rad(route.bank),
                    Trim::cruiseSpeed, w.sample(t, route.start, start));
    double dt = 1. / hz, offset = query == Query::mid ? .5 : query == Query::start ? 0. : 1.;
    Stats change, vertical, load, pitch, slip, speed, jitter;
    V3 previousPixels{};
    const double pixels = 540. / std::tan(rad(53) * .5);
    double agl = a.location.z - t.ground(a.location);
    double trim = a.load;
    for (int i = 0; i < hz * route.seconds; ++i) {
        V3 flow = w.sample(t, a.location + a.velocity * (offset * dt), start + (i + offset) * dt);
        V3 delta = (flow - a.wind) / dt;
        Rotation pose = a.pose;
        integrate(a, {}, flow, dt);
        agl = std::min(agl, a.location.z - t.ground(a.location));
        if (report) {
            // Project the previous central ray into a rigid, 1080p
            // body-mounted camera. Excludes parallax and stabilization.
            V3 ray = a.pose.inverse() * (pose * north);
            V3 motion = V3{ray.x, -ray.z, 0} * (pixels / ray.y);
            if (i > 0) {
                jitter.add(length(motion - previousPixels));
            }
            previousPixels = motion;
        }
        if (report && i > 0) {
            change.add(length(delta));
            vertical.add(delta.z);
            load.add(a.load - trim);
            pitch.add(deg(a.rates.x));
            slip.add(deg(a.beta));
            speed.add(a.speed - Trim::cruiseSpeed);
        }
    }
    if (report) {
        std::printf("%-13s %2d s · epoch %g · min AGL %.2f m · Δh %+.2f m\n", route.name,
                    route.seconds, start, agl, a.location.z - route.start.z);
        change.print("|Δwind|/dt (m/s²)");
        vertical.print("Δwind.z/dt (m/s²)");
        load.print("load - trim (g)");
        pitch.print("pitch rate (deg/s)");
        jitter.print("Δimage shift (px)");
        slip.print("slip (deg)");
        speed.print("speed - trim (m/s)");
    }
    return a;
}
} // namespace

int main(int argc, char **) {
    bool full = argc > 1;
    for (const auto &route : routes) {
        Terrain t;
        if (route.asset) {
            t.load({&route.asset, 1}, 1);
        }
        for (double epoch : {0., 8316.275, 74272.45}) {
            if (!full && epoch > 0) {
                continue;
            }
            constexpr int hz = Timeline::hz;
            auto reference = run(t, route, epoch, 4 * hz, Query::mid, false);
            auto compare = [&](const char *name, const Airframe &a) {
                double position = length(a.location - reference.location);
                double speed = length(a.velocity - reference.velocity);
                double angle = deg(length((a.pose.inverse() * reference.pose).vector()));
                std::printf("  %-20s final Δpos %.5f m, Δv %.5f m/s, Δθ %.6f°\n", name, position,
                            speed, angle);
            };
            compare("midpoint 240 Hz", run(t, route, epoch, hz, Query::mid, true));
            compare("start 240 Hz", run(t, route, epoch, hz, Query::start, false));
            compare("end 240 Hz", run(t, route, epoch, hz, Query::end, false));
            compare("midpoint 480 Hz", run(t, route, epoch, 2 * hz, Query::mid, false));
        }
    }
}
