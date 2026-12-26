#include "contact.arc.hpp"
#include <chrono>
#include <cstdio>
#include <vector>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 4341101u;
    seed = seed * 1664525u + 1013904223u;
    return (seed + .5) / 4294967296.;
}

V3 draw() {
    return {2 * sample() - 1., 2 * sample() - 1., 2 * sample() - 1.};
}

Pilot controls() {
    return {2 * sample() - 1., 2 * sample() - 1., 2 * sample() - 1., 0., sample()};
}

double determinant(V3 p, V3 q) {
    return p.x * q.y - p.y * q.x;
}

// Independent static overlap by testing all projected polygon vertices.
// An overlap corner is an aircraft vertex, a terrain vertex or crossed
// projected edges. The altitude difference is linear on the polygon.
bool overlap(contact::Triangle t, contact::Wedge w, double e = 0.) {
    V3 p[]{t.a, t.b, t.c};
    double x = -3 * e, y = -e, s = w.size + 4 * e;
    V3 q[]{{x, y}, {x + s, y}, {x + s, y + s}};
    auto inside = [&](V3 a) { return w.clearance(a) <= e; };
    for (auto a : p) {
        if (a.x <= x + s && a.y >= y && a.x - a.y >= x - y && inside(a)) {
            return true;
        }
    }
    V3 ab = p[1] - p[0], ac = p[2] - p[0];
    double d = determinant(ab, ac);
    if (std::abs(d) > 1.e-19) {
        for (auto a : q) {
            double u = determinant(a - p[0], ac) / d, v = determinant(ab, a - p[0]) / d;
            if (u >= 0. && v >= 0. && u + v <= 1. && inside(p[0] + ab * u + ac * v)) {
                return true;
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        V3 u = p[(i + 1) % 3] - p[i];
        for (int j = 0; j < 3; ++j) {
            V3 v = q[(j + 1) % 3] - q[j], r = q[j] - p[i];
            double a = determinant(u, v);
            if (std::abs(a) < 1.e-19) {
                continue;
            }
            double f = determinant(r, v) / a, g = determinant(r, u) / a;
            if (f >= 0. && f <= 1. && g >= 0. && g <= 1. && inside(p[i] + u * f)) {
                return true;
            }
        }
    }
    return false;
}

struct Pair {
    Airframe a, b;
    contact::Triangle shape;
    const contact::Piece &piece;
    contact::Facet facet;
    double target;
    bool planted;

    Pair(int k, const contact::Hull &h)
        : piece(h.pieces[int(sample() * h.pieceCount)]),
          facet(74567.5, 102075.,
                {950., 945. + 10 * sample(), 945. + 10 * sample(), 945. + 10 * sample()}, k % 2),
          target(sample()), planted(sample() < .5) {
        auto f = h.faces[piece.faceStart + int(piece.faces * sample())];
        auto vertices = h.vertices.data() + piece.vertexStart;
        shape = {vertices[f.a].position(), vertices[f.b].position(), vertices[f.c].position()};
        a.pose = attitude(pi * sample(), 2 * sample() - 1., pi * sample());
        double angle = (k % 3 ? .0183 : pi) * sample();
        b.pose = a.pose * spin(unit(draw()) * angle);
        a.boost = sample();
        b.boost = k % 3 ? a.boost : sample();
        a.actuators = controls();
        b.actuators = k % 4 ? a.actuators : controls();
        V3 velocity = draw() * (k % 5 ? .52 : 35.);
        b.location = a.location + velocity;
        auto at = world(target);
        V3 centre = (at.a + at.b + at.c) / 3.;
        V3 local = facet.wedge.surface({1.6, .65, 0});
        local.z += planted ? -.001 - .2 * sample() : .002 + sample() * 2.;
        a.location = Point{} + facet.origin + facet.orient(local) - centre;
        b.location = a.location + velocity;
    }

    contact::Triangle world(double t) const {
        contact::Hinge h(piece.joint);
        double angle = std::lerp(h.angle(a.actuators), h.angle(b.actuators), t);
        auto rotation = interpolate(a.pose, b.pose, t);
        V3 position = (a.location - Point{}) + (b.location - a.location) * t;
        auto transform = [&](V3 p) {
            return position + rotation * wyvern::sweptPoint(h.apply(p, angle),
                                                            std::lerp(a.boost, b.boost, t),
                                                            piece.joint);
        };
        return {transform(shape.a), transform(shape.b), transform(shape.c)};
    }

    bool test(double t, double e = 0.) const {
        return overlap(facet.local(world(t)), facet.wedge, e);
    }

    contact::Witness run() const {
        contact::Body body(a, b, a.location - Point{});
        contact::Motion motion(body, piece);
        contact::Cast cast{motion, shape, facet};
        contact::Witness hit;
        cast.visit(0., 1., cast.at(0), cast.at(1), hit);
        return hit;
    }
};

void benchmark(const contact::Hull &h) {
    constexpr int n = 24;
    std::array<double, 512> us{};
    std::vector<Pair> cases;
    cases.reserve(n);
    double sum = 0.;
    for (auto &dt : us) {
        cases.clear();
        for (int i = 0; i < n; ++i) {
            cases.emplace_back(i, h);
        }
        auto start = std::chrono::steady_clock::now();
        for (auto &c : cases) {
            sum += c.run().time;
        }
        dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() *
             1.e6 / n;
    }
    std::sort(us.begin(), us.end());
    std::printf("Rotating triangle µs median %.3f p95 %.3f p99 %.3f · %.3f\n", us[256], us[486],
                us[506], sum);
    for (double yaw : {.01, 2.7}) {
        Airframe a, b;
        contact::Piece piece{};
        piece.radius = .5;
        b.pose = spin(zenith * yaw);
        auto start = std::chrono::steady_clock::now();
        int repetitions = yaw < .1 ? 128 : 16;
        for (int i = 0; i < repetitions; ++i) {
            contact::Body body(a, b, {1.72, .68, .00004 + i * 1.e-8});
            contact::Motion m(body, piece);
            contact::Cast cast{
                m, {{-.3, -.25, 0.}, {.3, -.25, 0.}, {.3, .25, 0.}}, {0, 0, {}, false}};
            contact::Witness hit;
            cast.visit(0., 1., cast.at(0), cast.at(1), hit);
            sum += hit.time;
        }
        double sec =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("Clear 40 µm parallel yaw %.3f · %.3f µs · %.3f\n", yaw,
                    1.e6 * sec / repetitions, sum);
    }
}
} // namespace

int main(int argc, char **) {
    const auto &h = contact::shell();
    constexpr int count = 12000, steps = 128;
    int hits = 0, brackets = 0, miss = 0, late = 0, far = 0, planted = 0, hidden = 0, verified = 0;
    double early = 0., gap = 0.;
    for (int i = 0; i < count; ++i) {
        Pair c(i, h);
        auto hit = c.run();
        hits += hit.time <= 1.;
        planted += c.planted;
        double t = c.planted ? c.target : 2.;
        for (int j = 0; j <= steps; ++j) {
            double u = double(j) / steps;
            if (u > t) {
                break;
            }
            if (c.test(u)) {
                t = u;
                break;
            }
        }
        brackets += t <= 1.;
        if (hit.time <= 1.) {
            for (double d = 1.e-10; d < .01; d *= 1.5) {
                double probe = hit.time + d;
                if (probe >= t || probe > 1.) {
                    break;
                }
                if (c.test(probe)) {
                    t = probe;
                    break;
                }
            }
        }
        if (t <= 1.) {
            ++verified;
            hidden += !c.test(0.) && !c.test(1.);
            double lo = std::max(0., t - 1. / steps);
            if (t > 0.) {
                for (int j = 0; j < 28; ++j) {
                    double m = .5 * (lo + t);
                    if (c.test(m)) {
                        t = m;
                    } else {
                        lo = m;
                    }
                }
            }
            miss += hit.time > 1.;
            late += hit.time > t + 1.e-9;
            early = std::max(early, t - hit.time);
        }
        if (hit.time <= 1.) {
            far += !c.test(hit.time, .00006);
            auto p = c.facet.local(hit.point);
            gap = std::max(gap, length(c.facet.wedge.surface(p) - p));
        }
    }
    std::printf("%d rotating casts · %d planted · %d hits, %d sampled, %d verified, %d hidden\n",
                count, planted, hits, brackets, verified, hidden);
    std::printf("%d missed, %d late, %d outside 60 µm · max early fraction %.5g · "
                "surface error %.3g m\n",
                miss, late, far, early, gap);
    if (argc > 1) {
        benchmark(h);
    }
    return miss || late || far || gap > 1.e-8;
}
