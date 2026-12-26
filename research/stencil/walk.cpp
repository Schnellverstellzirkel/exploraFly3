// Orthogonal, oblique and skewed views of the walkway. The independent
// reference clips the projected pixel itself against each solid rectangle.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace {
struct Pt {
    double x, y;

    Pt operator+(Pt b) const { return {x + b.x, y + b.y}; }

    Pt operator-(Pt b) const { return {x - b.x, y - b.y}; }

    Pt operator*(double k) const { return {x * k, y * k}; }

    double det(Pt b) const { return x * b.y - y * b.x; }
};

struct Footprint {
    Pt p, dx, dy;

    double clipped(double x0, double x1, double y0, double y1) const {
        Pt a = (dx + dy) * .5, b = (dy - dx) * .5;
        std::array<Pt, 10> shape{p - a, p - b, p + a, p + b};
        int n = 4;
        auto half = [&](auto coord) {
            std::array<Pt, 10> out{};
            int m = 0;
            for (int j = 0; j < n; ++j) {
                Pt h = shape[j], k = shape[j + 1 < n ? j + 1 : 0];
                double u = coord(h), v = coord(k);
                if (u >= 0) {
                    out[m++] = h;
                }
                if ((u < 0) != (v < 0)) {
                    out[m++] = h + (k - h) * (u / (u - v));
                }
            }
            n = m;
            shape = out;
        };
        half([&](Pt r) { return r.x - x0; });
        half([&](Pt r) { return x1 - r.x; });
        half([&](Pt r) { return r.y - y0; });
        half([&](Pt r) { return y1 - r.y; });
        double twice = 0;
        for (int i = 1; i + 1 < n; ++i) {
            twice += (shape[i] - shape[0]).det(shape[i + 1] - shape[0]);
        }
        return .5 * std::abs(twice / dx.det(dy));
    }

    double reference() const {
        auto area = [&](double k) {
            return clipped(.692, 2.486 + k, -.181 - k, 1.343) +
                   clipped(.692, 1.590 + k, -.928 - k, -.181 - k);
        };
        return area(.0095) - area(-.0095);
    }

    double approximation(int mode) const {
        auto cdf = [&](double d, double a, double b) {
            a = std::abs(a);
            b = std::abs(b);
            if (mode == 3) {
                double hi = std::max(a, b), lo = std::max(1e-10, std::min(a, b));
                double h = std::max(0., .5 * (hi + lo) - std::abs(d)), u = std::min(h, lo);
                double tail = u * (h - .5 * u) / (hi * lo);
                return d < 0 ? tail : 1. - tail;
            }
            double w = mode == 2 ? std::hypot(a, b) : a + b;
            return std::clamp(.5 + d / w, 0., 1.);
        };
        auto x = [&](double v) { return cdf(v - p.x, dx.x, dy.x); };
        auto y = [&](double v) { return cdf(v - p.y, dx.y, dy.y); };
        if (mode == 0) {
            auto box = [&](double cx, double cy, double hx, double hy) {
                return (x(cx + hx) - x(cx - hx)) * (y(cy + hy) - y(cy - hy));
            };
            return std::max({box(2.486, .576, .0095, .767), box(2.038, -.181, .449, .0095),
                             box(1.59, -.555, .0095, .383), box(1.145, -.928, .453, .0095)});
        }
        auto area = [&](double k) {
            return (x(2.486 + k) - x(.692)) * (y(1.343) - y(-.181 - k)) +
                   (x(1.59 + k) - x(.692)) * (y(-.181 - k) - y(-.928 - k));
        };
        return area(.0095) - area(-.0095);
    }
};

struct Score {
    int n{};
    double sum{}, square{}, peak{};

    void add(double d) {
        ++n;
        sum += d;
        square += d * d;
        peak = std::max(peak, std::abs(d));
    }

    double rms() const { return std::sqrt(square / n); }
};
} // namespace

int main() {
    std::array<Score, 4> all{}, corners{}, axis{};
    constexpr Pt sites[]{{2.486, -.181}, {1.59, -.181}, {1.59, -.928}, {2.486, .45},
                         {2.018, -.181}, {1.59, -.545}, {1.15, -.928}};
    for (int ratio : {1, 2, 4, 8}) {
        for (int scale : {4, 8, 16, 32, 64}) {
            for (int i = 0; i < 5; ++i) {
                for (int j = 0; j < 7; ++j) {
                    double t = i * .345, s = j * .419, w = scale * .001;
                    Pt u{w * std::cos(t), w * std::sin(t)}, v{-u.y / ratio, u.x / ratio};
                    Pt dx = u * std::cos(s) + v * std::sin(s),
                       dy = v * std::cos(s) - u * std::sin(s);
                    for (int site = 0; site < 7; ++site) {
                        for (int y = -3; y <= 3; ++y) {
                            for (int x = -3; x <= 3; ++x) {
                                Pt offset{(x + .2) * (.003 + w * .15),
                                          (y - .19) * (.003 + w * .15)};
                                Footprint f{sites[site] + offset, dx, dy};
                                double ref = f.reference();
                                for (int m = 0; m < 4; ++m) {
                                    double d = f.approximation(m) - ref;
                                    all[m].add(d);
                                    if (site < 3) {
                                        corners[m].add(d);
                                    }
                                    if (i == 0 && j == 0) {
                                        axis[m].add(d);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    constexpr const char *names[]{"max", "union", "variance", "trapezoid"};
    for (int m = 0; m < 4; ++m) {
        auto a = all[m];
        printf("%9s  %d footprints  rms %.6f  bias %.6f  peak %.6f  corners %.6f  axis peak %.3g\n",
               names[m], a.n, a.rms(), a.sum / a.n, a.peak, corners[m].rms(), axis[m].peak);
    }
    return axis[1].peak < 1e-8 && all[2].rms() < all[0].rms() ? 0 : 1;
}
