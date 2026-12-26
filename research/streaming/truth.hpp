#pragma once
#include "shadow.hpp"
#include <limits>
#include <stdexcept>

// CPU-only reference. It sees every triangle along a solar meridian. The
// height of a triangle along a ray is affine, so the apparent slope from a
// fixed receiver can have no interior maximum. Crossing the grid diagonal
// matters just as much as crossing its horizontal and vertical boundaries.
namespace truth {
using namespace fly;

struct Field {
    VkExtent2D dims{};
    Heights heights;
    double peak{};
    bool bilinear{};

    void measure() {
        peak = std::max(0., altitude(*std::max_element(heights.begin(), heights.end())));
    }

    struct Quad {
        double a, b, c, d;

        double twist() const { return a - b - c + d; }

        double height(double u, double v, bool linear = false) const {
            if (linear) {
                return a + u * (b - a) + v * (c - a) + twist() * u * v;
            }
            return u > v ? a + u * (b - a) + v * (d - b) : a + v * (c - a) + u * (d - c);
        }

        V3 normal(double u, double v, bool linear = false) const {
            if (linear) {
                return unit({a - b - twist() * v, a - c - twist() * u, gridStep});
            }
            V3 n = u > v ? V3{a - b, b - d, gridStep} : V3{c - d, a - c, gridStep};
            return unit(n);
        }
    };

    Quad quad(int i, int j) const {
        auto p = heights.data() + size_t(j) * dims.width + i;
        return {altitude(p[0]), altitude(p[1]), altitude(p[dims.width]),
                altitude(p[dims.width + 1])};
    }

    double at(double x, double y, V3 *normal = nullptr) const {
        int i = int(floor(x)), j = int(floor(y));
        if (i < 0 || j < 0 || i >= int(dims.width) - 1 || j >= int(dims.height) - 1) {
            if (normal) {
                *normal = zenith;
            }
            return 0.;
        }
        auto q = quad(i, j);
        double h = q.height(x - i, y - j, bilinear);
        if (normal) {
            *normal = h <= 0 ? zenith : q.normal(x - i, y - j, bilinear);
        }
        return std::max(0., h);
    }

    double slope(V3 point, double u, double v, double low, double high) const {
        if (point.z >= peak) {
            return -1.;
        }
        double start = 0.;
        double maxStep = (peak - point.z) / (gridStep * low);
        auto clip = [&](double x, double direction, double size) {
            if (direction == 0.) {
                return x >= 0. && x <= size;
            }
            double near = -x / direction, far = (size - x) / direction;
            start = std::max(start, std::min(near, far));
            maxStep = std::min(maxStep, std::max(near, far));
            return start < maxStep;
        };
        if (!clip(point.x, u, dims.width - 1.) || !clip(point.y, v, dims.height - 1.)) {
            return low;
        }
        int i = std::clamp(int(floor(point.x + start * u)), 0, int(dims.width) - 2);
        int j = std::clamp(int(floor(point.y + start * v)), 0, int(dims.height) - 2);
        constexpr double inf = std::numeric_limits<double>::infinity();
        int sx = u < 0 ? -1 : 1, sy = v < 0 ? -1 : 1;
        double dx = u == 0. ? inf : 1. / std::abs(u);
        double dy = v == 0. ? inf : 1. / std::abs(v);
        double tx = u == 0. ? inf : ((i + (u > 0)) - point.x) / u;
        double ty = v == 0. ? inf : ((j + (v > 0)) - point.y) / v;
        double diagonal = u == v ? 0. : 1. / (u - v);
        double best = low;
        if (start > 0.) {
            double h =
                quad(i, j).height(point.x + start * u - i, point.y + start * v - j, bilinear);
            best = std::max(best, (h - point.z) / (start * gridStep));
        }
        int bound = int(dims.width + dims.height) + 1;
        for (int iter = 0; iter < bound; iter++) {
            if (i < 0 || j < 0 || i >= int(dims.width) - 1 || j >= int(dims.height) - 1) {
                break;
            }
            auto q = quad(i, j);
            double end = std::min(tx, ty);
            double td = ((i - j) - (point.x - point.y)) * diagonal;
            auto check = [&](double t) {
                if (t > 0.) {
                    double h = q.height(point.x + t * u - i, point.y + t * v - j, bilinear);
                    best = std::max(best, (h - point.z) / (t * gridStep));
                }
            };
            if (bilinear) {
                // Along a ray the bilinear source is quadratic, h=A+Bt+Ct².
                // Its apparent slope has a possible interior maximum where
                // C t²=A-z, with C<0. At contact use the tangent limit.
                double quadratic = q.twist() * u * v;
                if (quadratic < 0.) {
                    double x = point.x - i, y = point.y - j;
                    double a = q.height(x, y, true) - point.z;
                    if (a < quadratic * start * start && a > quadratic * end * end) {
                        check(std::sqrt(a / quadratic));
                    }
                    if (start == 0. && a == 0.) {
                        double b = (q.b - q.a) * u + (q.c - q.a) * v + q.twist() * (x * v + y * u);
                        best = std::max(best, b / gridStep);
                    }
                }
            } else if (td > start && td < end) {
                check(td);
            }
            check(end);
            if (best >= high || end >= maxStep) {
                break;
            }
            if (tx <= end) {
                i += sx;
                tx += dx;
            }
            if (ty <= end) {
                j += sy;
                ty += dy;
            }
            start = end;
        }
        return best;
    }
};

// A uniform-radiance circular solar cap on the unit sphere. At each azimuth
// solve the two limb altitudes exactly and integrate their visible solid
// angle. Sine substitution smooths the integrand at the two tangent rays.
struct Disc {
    static constexpr int limit = 129;

    struct Slice {
        double dx, dy, low, high, weight, top;
    } slices[limit];

    int count{};
    double area{};

    Disc(double azimuth, double elevation, int n) : count(n) {
        constexpr double radius = .00465;
        if (elevation <= radius || elevation + radius >= pi * .5 || n < 1 || n > limit) {
            throw std::runtime_error("Solar cap outside reference range");
        }
        double c = std::cos(elevation), s = std::sin(elevation);
        double extent = std::asin(std::sin(radius) / c);
        for (int i = 0; i < n; ++i) {
            double t = pi * ((i + .5) / n - .5), angle = extent * std::sin(t);
            double x = c * std::cos(angle);
            double centre = std::atan2(s, x);
            double half = std::acos(std::clamp(std::cos(radius) / std::hypot(s, x), -1., 1.));
            double top = std::sin(centre + half), bottom = std::sin(centre - half);
            double weight = std::cos(t);
            slices[i] = {std::sin(azimuth + angle),
                         std::cos(azimuth + angle),
                         std::tan(centre - half),
                         std::tan(centre + half),
                         weight,
                         top};
            area += weight * (top - bottom);
        }
    }

    double visible(const Field &f, V3 receiver) const {
        if (receiver.z >= f.peak) {
            return 1.;
        }
        double sum = 0;
        for (int i = 0; i < count; i++) {
            auto a = slices[i];
            double v = f.slope(receiver, a.dx, a.dy, a.low, a.high);
            if (v < a.high) {
                sum += a.weight * (a.top - v / std::sqrt(1. + v * v));
            }
        }
        return std::clamp(sum / area, 0., 1.);
    }
};
} // namespace truth
