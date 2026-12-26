#include "flight.hpp"
#include "foil.hpp"
#include "timeline.hpp"
#include "wind.hpp"
#include <cstdio>

using namespace fly;

namespace {
// Linearized strip theory. Delta lift per unit span is proportional to
// local chord times the normal wind speed at the quarter chord.
V3 quarter(double x) {
    auto wing = wyvern::wingSection(x);
    return {x, wing.leading - .25 * wing.chord(), wing.level};
}

struct Strip {
    V3 p;
    double chord;
};

struct Planform {
    double m0{}, m2{}, m4{};
    V3 mean{}, outer{};

    Planform() {
        constexpr int n = 2048;
        for (int i = 0; i < n; ++i) {
            double x = (i + .5) * wyvern::span / (2 * n);
            V3 q = quarter(x);
            q.x = 0.;
            double c = wyvern::wingSection(x).chord();
            m0 += c;
            m2 += c * x * x;
            m4 += c * x * x * x * x;
            mean += q * c;
            outer += q * (c * x * x);
        }
        mean *= 1. / m0;
        outer *= 1. / m2;
    }
};

struct Error {
    double sum2{}, peak{};
    int n{};

    void add(double v) {
        sum2 += v * v;
        peak = std::max(peak, std::abs(v));
        ++n;
    }

    double rms() const { return std::sqrt(sum2 / n); }
};

struct Response {
    double rate{}, bank{}, held{};
    Error rateError, bankError, heldError;

    void step(double target, double dt) {
        // Only a sensitivity estimate. Compare an undamped attitude
        // integral and a weak return to the last commanded bank.
        double next = std::lerp(rate, target, -std::expm1(-dt / .22));
        double increment = (next + rate) * .5 * dt;
        bank += increment;
        held = held * std::exp(-dt) + increment;
        rate = next;
        rateError.add(rate);
        bankError.add(bank);
        heldError.add(held);
    }
};

template <int n> void survey(const Planform &plan) {
    const double two = std::sqrt(plan.m2 / plan.m0);
    const double three = std::sqrt(plan.m4 / plan.m2);
    const double w = .5 * two * two / (three * three);
    std::printf("Span %g m · %d strips · 2 nodes ±%.4f · 3 nodes ±%.4f, outer weight %.6f\n",
                wyvern::span, n, two, three, w);
    std::array<Strip, n> strips;
    double area = 0., moment = 0.;
    for (int i = 0; i < n; ++i) {
        double x = ((i + .5) / n - .5) * wyvern::span;
        double c = wyvern::wingSection(x).chord();
        strips[i] = {quarter(x), c};
        area += c;
        moment += c * x * x;
    }

    struct Route {
        const char *name, *asset;
        Point start;
        double heading, slope, bank, sun, elevation;
    };

    constexpr Route routes[]{
        {"Ocean", nullptr, {32500, 32800, 24}, 46, 0, 0, 238, 25},
        {"Fjord", "assets/fjord.efh", {-3330, 9190, 90}, 159.2, 0, -21.1, 235.8, 31.8},
        {"Oldevatnet", "assets/olden.efh", {5130, -3170, 120}, 335.15, 0, 10.8, 203.4, 48.6},
        {"Skye", "assets/skye.efh", {7510, -1820, 545}, 337, 0, -1.5, 108.8, 27.1},
    };
    for (const auto &route : routes) {
        Wind wind;
        wind.sun = orientation(rad(route.sun), rad(route.elevation)).forward;
        Terrain field;
        if (route.asset) {
            field.load({&route.asset, 1}, 1);
        }
        Error rms, one, lift, second, third, p2, p3, p4;
        Response response;
        auto a = launch(route.start, rad(route.heading), rad(route.slope), rad(route.bank),
                        Trim::cruiseSpeed, wind.sample(field, route.start, 0.));
        constexpr double dt = Timeline::step;
        constexpr int stride = 4;
        for (int tick = 0; tick < Timeline::hz * 30; ++tick) {
            Point centre = a.location + a.velocity * (.5 * dt);
            double time = (tick + .5) * dt;
            V3 air = wind.sample(field, centre, time);
            if (tick % stride == 0) {
                Axes axes = a.pose.axes();
                auto normal = [&](V3 arm) {
                    V3 v = wind.sample(field, centre + axes.world(arm), time);
                    return dot(v, axes.up);
                };
                double impulse = 0., torque = 0.;
                for (auto &s : strips) {
                    double f = s.chord * normal(s.p);
                    impulse += f;
                    torque -= f * s.p.x;
                }
                double mean = impulse / area;
                double gradient = torque / moment;
                double l2 = normal(quarter(-two)), r2 = normal(quarter(two));
                double l3 = normal(quarter(-three)), r3 = normal(quarter(three));
                one.add(dot(air, axes.up) - mean);
                lift.add(normal(plan.mean) - mean);
                second.add(.5 * (l2 + r2) - mean);
                third.add((1 - 2 * w) * normal(quarter(0)) + w * (l3 + r3) - mean);
                rms.add(deg(gradient));
                p2.add(deg((l2 - r2) / (2 * two) - gradient));
                p3.add(deg((l3 - r3) / (2 * three) - gradient));
                double left = normal(plan.outer - east * three),
                       right = normal(plan.outer + east * three);
                p4.add(deg((left - right) / (2 * three) - gradient));
                response.step(deg(gradient), stride * dt);
            }
            integrate(a, {}, air, dt);
        }
        std::printf("%s · normal rms error [CG, centre of lift, 2, 3] %.5f %.5f %.5f %.5f m/s\n",
                    route.name, one.rms(), lift.rms(), second.rms(), third.rms());
        std::printf("  gradient rms %.4f, peak %.4f · rms error [2,3,moment] %.5f %.5f %.5f °/s\n",
                    rms.rms(), rms.peak, p2.rms(), p3.rms(), p4.rms());
        std::printf("  filtered rate %.4f °/s rms · free bank rms %.4f°, peak %.4f° · "
                    "held rms %.4f°, peak %.4f°\n",
                    response.rateError.rms(), response.bankError.rms(), response.bankError.peak,
                    response.heldError.rms(), response.heldError.peak);
    }
}
} // namespace

int main(int argc, char **) {
    Planform plan;
    survey<24>(plan);
    if (argc > 1) {
        survey<48>(plan);
    }
}
