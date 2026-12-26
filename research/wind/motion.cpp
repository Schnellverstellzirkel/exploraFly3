#include "contact.motion.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 175129u;
    seed = seed * 1664525u + 1013904223u;
    return (seed + .5) / 4294967296.;
}

double signedSample() {
    return 2 * sample() - 1.;
}

bool covers(contact::Bounds box, V3 p) {
    return p.x >= box.low.x && p.x <= box.high.x && p.y >= box.low.y && p.y <= box.high.y &&
           p.z >= box.low.z && p.z <= box.high.z;
}

Pilot controls() {
    return {signedSample(), signedSample(), signedSample(), 0., sample()};
}

V3 independent(V3 p, const contact::Hinge &h, double angle) {
    if (!h.joint) {
        return p;
    }
    V3 r = p - h.pivot;
    double c = std::cos(angle), s = std::sin(angle);
    return h.pivot + r * c + cross(h.axis, r) * s + h.axis * (dot(h.axis, r) * (1. - c));
}

bool test(const contact::Hull &h) {
    int failures = 0, count = 0;
    double worst = 0., ratio = 0., radius = 0., reach = 0., maxTick = 0.;
    for (int trial = 0; trial < 1024; ++trial) {
        Airframe a, b;
        a.location = {120000.5, 145220.8, 100.};
        b.location = a.location + V3{signedSample(), signedSample(), signedSample()} * 4.;
        a.pose = attitude(pi * signedSample(), pi * signedSample() * .5, pi * signedSample());
        double angle = trial < 512 ? sample() * 4.4 / 240 : sample() * pi;
        V3 axis = unit({signedSample(), signedSample(), signedSample()});
        b.pose = a.pose * spin(axis * angle);
        a.boost = trial % 4 == 0 ? 0. : trial % 4 == 1 ? 1. : sample();
        b.boost = trial < 512 ? a.boost : sample();
        a.actuators = controls();
        b.actuators = controls();
        if (trial < 512) {
            b.actuators = a.actuators;
        }
        if (trial % 2) {
            b.pose = {-b.pose.w, -b.pose.v};
        }
        contact::Body body(a, b, a.location - Point{});
        double start = trial % 3 ? 0. : .45 * sample(), end = trial % 3 ? 1. : 1. - .45 * sample();
        auto s = body.segment(start, end);
        auto bounds = body.sweep(h, s);
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &piece = h.pieces[i];
            contact::Motion m(body, piece);
            auto segment = m.segment(s);
            auto box = m.sweep(segment);
            double distance = m.pad(end - start);
            radius = std::max(radius, piece.radius);
            reach = std::max(reach, piece.reach);
            if (trial < 512) {
                maxTick = std::max(maxTick, distance);
            }
            for (double f : {.125, .5, .75, sample()}) {
                double t = std::lerp(start, end, f);
                auto pose = interpolate(a.pose, b.pose, t);
                auto matrix = m.at(t);
                V3 position = body.origin + body.travel * t;
                double theta = std::lerp(m.hinge.angle(a.actuators), m.hinge.angle(b.actuators), t);
                for (int j = 0; j < piece.count; ++j) {
                    V3 p = h.vertices[piece.vertexStart + j].position();
                    V3 w = wyvern::sweptPoint(independent(p, m.hinge, theta),
                                              std::lerp(a.boost, b.boost, t), piece.joint);
                    V3 point = position + pose * w;
                    V3 chord =
                        segment.a(m.local(p, start)) * (1. - f) + segment.b(m.local(p, end)) * f;
                    double error = length(point - chord);
                    worst = std::max(worst, length(point - matrix(m.local(p, t))));
                    double projected =
                        m.projectedCurvature(zenith) * (end - start) * (end - start) * .125 +
                        contact::cushion;
                    failures += std::abs(point.z - chord.z) > projected ||
                                length(w) > piece.radius + 1.e-10;
                    ratio = std::max(ratio, error / distance);
                    failures += !covers(box, point) || !covers(bounds, point) || error > distance;
                    ++count;
                }
            }
        }
    }
    std::printf("Motion · %d vertices · %d escapes · maximum radius %.6f m · hinge %.6f m\n", count,
                failures, radius, reach);
    std::printf(
        "Matrix vs direct %.3g m · maximum chord error/bound %.7f · body-only 240Hz pad %.5f mm\n",
        worst, ratio, maxTick * 1000);
    return failures == 0 && worst < 1.e-8;
}

void actuation(const contact::Hull &h) {
    Controls controls;
    Airframe a, b;
    double fixed = 0., moving = 0.;
    int joint = 0;
    b.pose = spin(north * (4.4 / 240));
    for (double command : {1., -1., 1., -1.}) {
        Pilot target{command, command, command, 0., command > 0. ? 1. : 0.};
        for (int tick = 0; tick < 120; ++tick) {
            a.actuators = b.actuators;
            b.actuators = controls.update(target, 1. / 240.);
            contact::Body body(a, b, {});
            for (int i = 0; i < h.pieceCount; ++i) {
                contact::Motion m(body, h.pieces[i]);
                if (!m.piece.joint) {
                    fixed = std::max(fixed, m.pad(1.));
                } else if (m.pad(1.) > moving) {
                    moving = m.pad(1.);
                    joint = m.piece.joint;
                }
            }
        }
    }
    std::printf("240 Hz 4.4 rad/s with full reversals · fixed %.4f mm · "
                "moving %.4f mm · joint %d\n",
                fixed * 1000, moving * 1000, joint);
}

template <class Query> void time(const char *label, Query query) {
    constexpr int n = 64;
    std::array<double, 512> ns{};
    double sum = 0.;
    std::array<Airframe, n + 1> frames;
    for (auto &dt : ns) {
        auto &first = frames[0];
        first.pose = attitude(pi * signedSample(), .4 * signedSample(), .6 * signedSample());
        first.actuators = controls();
        for (int i = 1; i <= n; ++i) {
            auto &a = frames[i - 1], &b = frames[i];
            b.pose = a.pose * spin({.001, .005, .002});
            b.actuators = a.actuators;
            b.actuators.brake = std::min(1., a.actuators.brake + .004);
            b.location = a.location + a.pose * north * .52;
        }
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) {
            contact::Body body(frames[i], frames[i + 1], {1000. + i * .52, -5000. + i * .41, 100.});
            auto s = body.segment(0., 1.);
            sum += query(body, s);
        }
        dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() *
             1.e9 / n;
    }
    std::sort(ns.begin(), ns.end());
    std::printf("%-10s ns median %.2f p95 %.2f p99 %.2f · %.2f\n", label, ns[256], ns[486], ns[506],
                sum);
}
} // namespace

int main(int argc, char **) {
    const auto &h = contact::shell();
    bool ok = test(h);
    actuation(h);
    if (argc > 1) {
        time("whole body", [&](auto &body, auto &s) {
            auto b = body.sweep(h, s);
            return b.low.z + b.low.x + b.high.y;
        });
        time("29 pieces", [&](auto &body, auto &s) {
            double total = 0.;
            for (int i = 0; i < h.pieceCount; ++i) {
                contact::Motion m(body, h.pieces[i]);
                auto box = m.sweep(m.segment(s));
                total += box.low.z + box.low.x + box.high.y;
            }
            return total;
        });
    }
    return !ok;
}
