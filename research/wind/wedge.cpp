#include "contact.wedge.hpp"
#include <array>
#include <chrono>
#include <cstdio>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 9923u;
    seed = seed * 1664525u + 1013904223u;
    return (seed + .5) / 4294967296.;
}

V3 draw() {
    return {2 * sample() - 1., 2 * sample() - 1., 2 * sample() - 1.};
}

struct Query {
    contact::Triangle shape;
    V3 velocity;
    contact::Wedge wedge;

    explicit Query(int n) {
        V3 a = draw() * 3.5 + V3{1.25, 1.25, 1.};
        double size = sample() * 1.75;
        shape = {a, a + draw() * size, a + draw() * size};
        velocity = draw() * .52;
        wedge = {4 * sample() - 2., 4 * sample() - 2.};
        switch (n % 8) {
        case 0:
            velocity = {};
            break;
        case 1:
            break;
        case 2:
            velocity = draw() * 48.;
            shape = shape + velocity * (-sample());
            break;
        case 3:
            shape.b.x = shape.c.x = a.x;
            velocity = draw() * 5.;
            break;
        case 4:
            wedge = {40 * sample() - 20., 40 * sample() - 20.};
            shape.a = wedge.surface(a);
            shape.b = wedge.surface(shape.b);
            shape.c = wedge.surface(shape.c);
            velocity = draw() * 3.;
            break;
        case 5: {
            double t = sample();
            velocity = {0., -.5, -1.};
            a = {2.5, 2.5, 2.5 * (wedge.gx + wedge.gy)};
            a -= velocity * t;
            shape = {a, a + east, a + east + north};
            break;
        }
        case 6:
            shape = {a, a + draw() * .00001, a + draw() * .00001};
            velocity = draw() * 3.;
            break;
        case 7:
            velocity = {.31, -.23, -4.};
            a = {1.8, .65, wedge.gx * 1.8 + wedge.gy * .65 + sample() * 4.};
            shape = {a, a + draw() * .25, a + draw() * .25};
            break;
        }
    }
};

// Independent three-variable linear program. Triangle point A + u AB +
// v AC + t velocity. Intersect all triples of constraint planes, retain
// feasible vertices, and minimize t by enumeration in extended precision.
using Real = long double;

struct Row {
    Real x, y, z, d{};

    Real dot(Row v) const { return x * v.x + y * v.y + z * v.z; }

    Row cross(Row v) const { return {y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x}; }

    Row operator*(Real f) const { return {x * f, y * f, z * f, d * f}; }

    Row operator+(Row b) const { return {x + b.x, y + b.y, z + b.z, d + b.d}; }
};

double oracle(const Query &q) {
    auto &[a, b, c] = q.shape;
    V3 u = b - a, v = c - a, t = q.velocity;
    Row x{u.x, v.x, t.x, a.x}, y{u.y, v.y, t.y, a.y}, z{u.z, v.z, t.z, a.z};
    Row rows[]{{-1, 0, 0}, {0, -1, 0},    {1, 1, 0, -1},
               {0, 0, -1}, {0, 0, 1, -1}, x + Row{0, 0, 0, -q.wedge.size},
               y * (-1),   y + x * (-1),  z + x * (-q.wedge.gx) + y * (-q.wedge.gy)};
    Real best = 2.;
    for (int i = 0; i < 7; ++i) {
        for (int j = i + 1; j < 8; ++j) {
            Row ab = rows[i].cross(rows[j]);
            for (int k = j + 1; k < 9; ++k) {
                Real d = ab.dot(rows[k]);
                if (std::abs(d) < 1.e-24L) {
                    continue;
                }
                Row p = (ab * rows[k].d + rows[j].cross(rows[k]) * rows[i].d +
                         rows[k].cross(rows[i]) * rows[j].d) *
                        (-1 / d);
                if (p.z >= best || p.z > 1. + 1.e-12L || p.z < -1.e-12L) {
                    continue;
                }
                bool ok = true;
                for (auto row : rows) {
                    if (row.dot(p) + row.d > 1.e-12L) {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    best = std::clamp(p.z, 0.L, 1.L);
                }
            }
        }
    }
    return double(best);
}

void benchmark() {
    constexpr int n = 128;
    std::array<double, 512> ns{};
    double sum = 0.;
    std::vector<Query> queries;
    queries.reserve(n);
    for (auto &dt : ns) {
        queries.clear();
        for (int i = 0; i < n; ++i) {
            queries.emplace_back(i);
        }
        auto start = std::chrono::steady_clock::now();
        for (auto &q : queries) {
            contact::Interval r;
            if (r.cast(q.shape, q.velocity, q.wedge)) {
                sum += r.low + r.high;
            }
        }
        dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() *
             1.e9 / n;
    }
    std::sort(ns.begin(), ns.end());
    std::printf("Triangle to wedge ns median %.2f p95 %.2f p99 %.2f · %.3f\n", ns[256], ns[486],
                ns[506], sum);
}
} // namespace

int main(int argc, char **) {
    constexpr int count = 100000;
    int hits = 0, miss = 0, early = 0, late = 0, lost = 0;
    double gap = 0., drift = 0.;
    for (int i = 0; i < count; ++i) {
        Query q(i);
        double t = oracle(q);
        contact::Interval r;
        bool impact = r.cast(q.shape, q.velocity, q.wedge);
        hits += t <= 1.;
        miss += t <= 1. && !impact;
        early += t > 1. && impact;
        if (!impact) {
            continue;
        }
        late += r.low > t + 1.e-10;
        if (t <= 1.) {
            drift = std::max(drift, t - r.low);
        }
        V3 p;
        if (!q.wedge.lowest(q.shape + q.velocity * r.low, p)) {
            ++lost;
            continue;
        }
        gap = std::max(gap, q.wedge.clearance(p));
    }
    std::printf("%d wedge trials · %d contacts · %d missed, %d late, %d false alarms · %d absent "
                "witnesses\n",
                count, hits, miss, late, early, lost);
    std::printf("Earliest fraction bias %.6g · highest witness %.7g m\n", drift, gap);
    if (argc > 1) {
        benchmark();
    }
    return miss || late || early || lost || gap > 1.e-6;
}
