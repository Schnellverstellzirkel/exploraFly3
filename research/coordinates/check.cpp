#include "nearby.hpp"
#include <algorithm>
#include <array>
#include <cfenv>
#include <cstdio>
#include <random>

using namespace points;

namespace {
void require(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

struct Errors {
    double sum = 0, maximum = 0;
    int count = 0;

    void add(Point delta) {
        const double e = norm2(delta);
        sum += e;
        maximum = std::max(maximum, e);
        ++count;
    }

    void report(const char *label) const {
        std::printf("%-15s %13.6f  %13.6f\n", label, std::sqrt(sum / count) * 1e6,
                    std::sqrt(maximum) * 1e6);
    }
};

// Check the encoder against nearby lattice sites directly, independent of
// the two-candidate search and integer packing in points.hpp.
template <Grid G> void check_nearest(Point a, double measured) {
    const auto ix = int64_t(std::floor(a.x / step));
    const auto iy = int64_t(std::floor(a.y / step));
    const auto iz = int64_t(std::floor(a.z / tick));
    for (auto i = ix - 1; i <= ix + 1; ++i) {
        for (auto j = iy - 1; j <= iy + 1; ++j) {
            for (auto k = iz - 1; k <= iz + 1; ++k) {
                const double dx = G == Axis ? 0 : double(G == BCC ? k & 1 : j & 1) * .5;
                const double dy = G == BCC ? double(k & 1) * .5 : 0;
                const Point site{(double(i) + dx) * step, (double(j) + dy) * step,
                                 double(k) * tick};
                require(measured <= norm2(a - site) + 1e-22, "closer lattice site");
            }
        }
    }
}

template <Grid G> constexpr double bound2() {
    return step * step * (G == Axis ? 9. / 16 : G == Rows ? 29. / 64 : 5. / 16);
}

template <Grid G> void check(Point a, Point b, Errors &stats, bool exhaustive) {
    const Code q = encode<G>(a);
    const Point p = decode<G>(q);
    require(encode<G>(p) == q, "unstable code");
    const double d2 = norm2(p - a);
    require(d2 <= bound2<G>() + 1e-22, "point error exceeds theoretical bound");
    if (exhaustive) {
        check_nearest<G>(a, d2);
    }
    stats.add(p - a);
    const auto other = encode<G>(b);
    require(near_delta<G>(other, q) == narrow(decode<G>(other) - p), "near difference");
}

template <Grid G> void edge_cases(Point farthest) {
    require(norm2(decode<G>(encode<G>(farthest)) - farthest) == bound2<G>(), "loose bound");
    Errors unused;
    for (double x :
         {-limit.x, -262144., -131072., -tick * 1., 0., tick * 1., 131072., 262144., limit.x}) {
        for (double y : {-limit.y, -tick * 1., 0., tick * 1., limit.y}) {
            for (double z : {-limit.z, -tick * 1., 0., tick * 1., limit.z}) {
                const Point a{x, y, z};
                check<G>(a, {x * .99, y * .99, z * .99}, unused, true);
                const auto p = decode<G>(encode<G>(a));
                const auto b = Point{x == 0 ? .001 : x - std::copysign(.001, x), y, z};
                check<G>(a, b, unused, true);
                require(norm2(p - a) <= bound2<G>(), "edge of box");
            }
        }
    }
    for (auto bad : {Point{500001, 0, 0}, Point{0, -500001, 0}, Point{0, 0, 31251},
                     Point{NAN, 0, 0}, Point{0, INFINITY, 0}}) {
        bool threw = false;
        try {
            (void)encode<G>(bad);
        } catch (const std::out_of_range &) {
            threw = true;
        }
        require(threw, "invalid coordinate accepted");
    }
    const auto left = encode<G>({-limit.x, 0, 0}), right = encode<G>({limit.x, 0, 0});
    require((decode<G>(right) - decode<G>(left)).x == 1000000, "wide delta");
    require(near_delta<G>(right, left).x != 1000000, "expected alias beyond near domain");
    auto q = encode<G>({100000, 0, 0});
    for (int i = 0; i < 10000; ++i) {
        q = encode<G>(decode<G>(q) + Point{.00001, 0, 0});
    }
    require(decode<G>(q).x == 100000, "expected loss of tiny increments");
}

template <Grid G> double level_spread() {
    const auto z = [](double x) { return decode<G>(encode<G>({x, x, step / 4})).z; };
    return std::abs(z(step / 2) - z(0));
}

void check_layers(Point p, Errors *stats = nullptr) {
    const auto code = layers::store(p);
    require(code.block < layers::nx * layers::ny * layers::nz, "block address");
    const auto decoded = layers::restore(code);
    const auto index = nearby::absolute(nearby::permute(code));
    require(index == layers::indices(layers::block_origin(code.block), layers::payload(code)),
            "address permutation");
    require(norm2(decoded - p) <= layers::radius() * layers::radius(), "layer radius");
    require(layers::restore(layers::store(decoded)) == decoded, "layer stability");
    const auto flat = layers::restore(layers::store({-p.y, p.x, p.z}));
    require(decoded.z == flat.z, "different heights on a plane");
    if (stats) {
        stats->add(decoded - p);
    }
}

void check_nearby(Point p, Point q) {
    const auto v = nearby::Window(p).scaled(nearby::permute(layers::store(q)));
    const Point got{double(v.x) * layers::a * 0x1p-41, double(v.y) * layers::b * 0x1p-33,
                    double(v.z) * layers::c * 0x1p-39};
    const Point want = layers::restore(layers::store(q)) - layers::restore(layers::store(p));
    require(got == want, "nearby carry or sign");
}

void check_layer_boundaries() {
    for (Point bad : {Point{-500001, 0, 0}, Point{0, NAN, 0}, Point{0, 0, INFINITY}}) {
        bool threw = false;
        try {
            (void)layers::store(bad);
        } catch (const std::out_of_range &) {
            threw = true;
        }
        require(threw, "layer accepted invalid input");
    }
    for (double x : {-limit.x, -limit.x + 1e-5, -1e-5, 0., 1e-5, limit.x - 1e-5, limit.x}) {
        for (double y : {-limit.y, -limit.y + 1e-5, -1e-5, 0., 1e-5, limit.y - 1e-5, limit.y}) {
            for (double z : {-limit.z, -limit.z + 1e-5, 0., limit.z - 1e-5, limit.z}) {
                check_layers({x, y, z});
            }
        }
    }
    for (int64_t i = 0; i < layers::nx; ++i) {
        check_layers(layers::position(layers::site({i * layers::xy_count - layers::bias.x, 0, 0})));
    }
    for (int64_t i = 0; i < layers::ny; ++i) {
        check_layers(layers::position(layers::site({0, i * layers::xy_count - layers::bias.y, 0})));
    }
    for (int64_t i = 0; i < layers::nz; ++i) {
        check_layers(layers::position(layers::site({0, 0, i * layers::z_count - layers::bias.z})));
    }
    // Close to an interior Voronoi vertex, with equally distant Z layers.
    const Point corner{layers::a * layers::unit,
                       (layers::b - double(layers::a * layers::a) / (4 * layers::b)) * layers::unit,
                       layers::c * layers::unit};
    check_layers(corner);
    require(std::sqrt(norm2(layers::restore(layers::store(corner)) - corner)) > 73.337e-6,
            "expected witness close to the lower bound");
    // Both signs of each carry and both carries at the same time.
    for (int x : {-1, 0, 1}) {
        for (int z : {-1, 0, 1}) {
            const auto i = Index{(288LL << 24) - layers::bias.x, 0, (6LL << 26) - layers::bias.z};
            const Point p = layers::position(layers::site(i));
            const Point d{x * 434.49, 96512.49, z * 1419.99};
            check_nearby(p - d, p + d);
            check_nearby(p + d, p - d);
        }
    }
    // Outside the window, words can describe a misleadingly close point.
    // The full address must still be correct.
    const Point far{1800, 0, 0};
    const auto full = layers::store(far);
    const auto words = nearby::permute(full);
    const auto actual = layers::position(layers::site(nearby::absolute(words)));
    require(actual == layers::restore(full), "full address failed outside window");
    require(nearby::Window({0, 0, 0}).delta(words).x != float(actual.x),
            "expected X alias beyond window");

    Point stored{0, 0, 0};
    for (int i = 0; i < 10000; ++i) {
        stored = layers::restore(layers::store(stored + Point{.00001, 0, 0}));
    }
    require(stored == Point{0, 0, 0}, "expected tiny updates to vanish on the layer grid");
}

void translate_pair() {
    // Sample one complete rounding interval, avoiding exact halfway ties.
    constexpr int n = 62500;
    std::puts("\n1 mm X gap, 62,500 alignments per location");
    std::puts("    X (m)   f32 step (mm)   collapsed    max error after subtract-first (nm)");
    for (float x : {1000.f, 10000.f, 100000.f, 499999.f}) {
        const double spacing = std::nextafter(x, INFINITY) - x;
        int lost = 0;
        double worst = 0;
        for (int i = 0; i < n; ++i) {
            const double a = x + (i + .5) * spacing / n, b = a + .001;
            lost += float(b) == float(a);
            worst = std::max(worst, std::abs(double(float(b - a)) - .001));
        }
        std::printf("%9.0f %14.9f %9d  %18.9f\n", double(x), spacing * 1000, lost, worst * 1e9);
        require(worst < 1.2e-10, "local displacement lost precision");
        if (x == 100000.f) {
            require(lost == 54500, "phase sweep mismatch");
        }
    }
    // Translate an exactly representable 3D pair across signs and cell faces.
    const Point d{0x1p-10, -0x1p-11, 0x1p-12};
    for (double t : {-499999., -131072., -128., 0., 128., 131072., 499999.}) {
        const Point start{t, -t, t / 32}, end = start + d;
        require(widen(narrow(end - start)) == d, "translated dyadic pair changed");
        const auto p = layers::restore(layers::store(start)),
                   q = layers::restore(layers::store(end));
        require(std::sqrt(norm2((q - p) - d)) <= 2 * layers::radius(), "pair exceeds two radii");
    }
    // An origin-relative float also needs the correct origin on each side.
    const auto cell = [](double x) {
        const auto base = std::nearbyint(x / 256) * 256;
        return base + double(float(x - base));
    };
    const double gap = cell(128.0005) - cell(127.9995);
    require(std::abs(gap - .001) < 8e-6, "cell face discontinuity");
    std::printf("1 mm across the 128 m cell face: %.9f mm\n", gap * 1000);
}
} // namespace

int main() {
    require(std::fegetround() == FE_TONEAREST, "requires round-to-nearest");
    edge_cases<Axis>({step / 2, step / 2, step / 4});
    edge_cases<Rows>({step / 2, 3 * step / 8, step / 4});
    edge_cases<BCC>({step / 2, step / 4, 0});
    require(level_spread<Axis>() == 0 && level_spread<Rows>() == 0 && level_spread<BCC>() == tick,
            "flat layer example");
    const Point a{100000, 0, 0}, b{100000.001, 0, 0};
    require(narrow(a) == narrow(b), "expected f32 collapse");
    std::printf("1 mm at 100 km, measured in mm\n"
                "world f32 %.10f | world f64 %.10f | f64 then f32 %.10f | axis grid %.10f\n",
                (double(narrow(b).x) - narrow(a).x) * 1000, (b.x - a.x) * 1000,
                double(narrow(b - a).x) * 1000,
                (decode<Axis>(encode<Axis>(b)) - decode<Axis>(encode<Axis>(a))).x * 1000);
    translate_pair();
    check_layer_boundaries();
    std::array<Errors, 6> s{};
    std::mt19937_64 random(0xE3F1);
    const auto sample = [&](double r) { return (double(random() >> 11) * 0x1p-52 - 1) * r; };
    const auto around = [](double x) { return std::nearbyint(x / 256) * 256; };
    for (int i = 0; i < 1000000; ++i) {
        const Point p{sample(limit.x), sample(limit.y), sample(limit.z)};
        const auto clamp = [&](double x, double bound) {
            return std::clamp(x + sample(100000), -bound, bound);
        };
        const Point other{clamp(p.x, limit.x), clamp(p.y, limit.y), clamp(p.z, limit.z)};
        s[0].add(widen(narrow(p)) - p);
        const Point origin{around(p.x), around(p.y), around(p.z)};
        s[1].add((origin + widen(narrow(p - origin))) - p);
        check<Axis>(p, other, s[2], i < 4096);
        check<Rows>(p, other, s[3], i < 4096);
        check<BCC>(p, other, s[4], i < 4096);
        check_layers(p, &s[5]);
        const Point start{p.x * .99, p.y * .60, p.z * .90};
        check_nearby(start, start + Point{sample(869), sample(193025), sample(2840)});
    }
    std::puts("\n1,000,000 positions, Euclidean point error in micrometres\n"
              "                       RMS        sampled max");
    s[0].report("world f32");
    s[1].report("cell f32");
    s[2].report("axis grid");
    s[3].report("offset rows");
    s[4].report("BCC");
    s[5].report("layers");
    const double lower = std::cbrt(1.e12 * 62500 * 0x1p-97);
    std::printf("Equal-height lower bound %.9f um, layer upper bound %.9f um (%.6f ppm gap)\n",
                lower * 1e6, layers::radius() * 1e6, (layers::radius() / lower - 1) * 1e6);
    std::printf("\nExact worst-case um: %.6f %.6f %.6f\n"
                "Equal-Z counterexample, decoded height spread in um: %.6f %.6f %.6f\n",
                std::sqrt(bound2<Axis>()) * 1e6, std::sqrt(bound2<Rows>()) * 1e6,
                std::sqrt(bound2<BCC>()) * 1e6, level_spread<Axis>() * 1e6,
                level_spread<Rows>() * 1e6, level_spread<BCC>() * 1e6);
    std::puts("All checks passed.");
}
