// Exact maximum apparent slope along a bearing through a bilinear elevation
// grid, with quadratic Earth drop. Data rows increase northwards.
// This is an offline measurement probe and has no runtime renderer cost.
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr double inf = std::numeric_limits<double>::infinity();
constexpr double drop = 1. / (2. * 6371000.);

struct Grid {
    const float *height;
    int side;
    double pitch;
    double x, y, z; // observer in sample coordinates (z remains in metres)

    void profile(const double *ray, double *out) const {
        // Unit horizontal bearing, horizontal distances in metres.
        const double u = ray[0] / pitch, v = ray[1] / pitch;
        double start = ray[2], stop = ray[3];
        out[0] = -inf;
        out[1] = 0.;
        auto clip = [&](double origin, double speed) {
            if (speed == 0.) {
                return origin >= 0. && origin <= side - 1;
            }
            double a = -origin / speed, b = (side - 1 - origin) / speed;
            start = std::max(start, std::min(a, b));
            stop = std::min(stop, std::max(a, b));
            return start < stop;
        };
        if (start <= 0. || !clip(x, u) || !clip(y, v)) {
            return;
        }
        int i = std::clamp(int(std::floor(x + u * start)), 0, side - 2);
        int j = std::clamp(int(std::floor(y + v * start)), 0, side - 2);
        const int sx = u >= 0. ? 1 : -1, sy = v >= 0. ? 1 : -1;
        const double dx = u == 0. ? inf : 1. / std::abs(u);
        const double dy = v == 0. ? inf : 1. / std::abs(v);
        double tx = u == 0. ? inf : (i + (u > 0.) - x) / u;
        double ty = v == 0. ? inf : (j + (v > 0.) - y) / v;
        auto consider = [&](double s, double elevation) {
            double slope = elevation / s;
            if (slope > out[0]) {
                out[0] = slope;
                out[1] = s;
            }
        };
        while (start < stop && i >= 0 && i < side - 1 && j >= 0 && j < side - 1) {
            const double end = std::min({tx, ty, stop});
            const double a = x + u * start - i, b = y + v * start - j;
            const float *p = height + i + side * j;
            const double h = p[0], hx = p[1] - h, hy = p[side] - h;
            const double cross = p[side + 1] - h - hx - hy;

            // H(t) = A + B*(t-start) + C*(t-start)^2, as seen from the observer.
            const double A = h - z + a * hx + b * (hy + a * cross) - drop * start * start;
            const double B = u * (hx + cross * b) + v * (hy + cross * a) - 2. * drop * start;
            const double C = cross * u * v - drop;
            if (out[1] == 0.) {
                consider(start, A);
            }
            const double dt = end - start;
            consider(end, A + dt * (B + dt * C));
            // The sign of d(H/t)/dt is that of g + C*(t^2 - start^2).
            const double g = start * B - A;
            if (g > 0. && C < 0. && g + C * dt * (start + end) < 0.) {
                double t = std::sqrt(start * start - g / C);
                double l = t - start;
                consider(t, A + l * (B + l * C));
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
    }
};
} // namespace

extern "C" void bank_profile(const float *height, int side, double pitch, const double *eye,
                             const double *rays, double *out, int count) {
    const Grid grid{height, side, pitch, eye[0], eye[1], eye[2]};
    for (int i = 0; i < count; ++i) {
        grid.profile(rays + 4 * i, out + 2 * i);
    }
}

// Many terrain receivers and common azimuths. Angles refer to the same grid
// as bank_profile. Bound traversal by the greatest height and minimum rise.
extern "C" void bank_shade(const float *height, int side, double pitch, const double *eyes,
                          int count, const double *directions, int bearings, double *out,
                          double start, double ceiling, double rise) {
    for (int i = 0; i < count; ++i) {
        auto eye = eyes + 3*i;
        const Grid grid{height, side, pitch, eye[0], eye[1], eye[2]};
        double stop = std::max(start + 1., (ceiling - eye[2]) / rise);
        for (int j = 0; j < bearings; ++j) {
            double ray[]{directions[2*j], directions[2*j+1], start, stop};
            double value[2];
            grid.profile(ray, value);
            out[i*bearings+j] = value[0];
        }
    }
}
