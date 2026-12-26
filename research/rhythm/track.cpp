// Track fixed cockpit details in a luma stream. See README for the measurement protocol.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
constexpr int W = 1024, H = 576, N = W * H;
using Frame = std::array<std::uint8_t, N>;
static Frame frame;

struct Point {
    double x = 0, y = 0;
};

struct Estimate {
    Point d;
    double correlation;
};

constexpr int radius = 12;
constexpr int diameter = 2 * radius + 1;
constexpr int count = diameter * diameter;

struct Kernel {
    double a, b, c, d;

    explicit Kernel(double t) {
        double u = 1 - t;
        a = -.5 * t * u * u;
        d = -.5 * u * t * t;
        b = u * (1 + .5 * t * (2 - 3 * t));
        c = t * (1 + .5 * u * (2 - 3 * u));
    }

    double interp(double p0, double p1, double p2, double p3) const {
        return a * p0 + b * p1 + c * p2 + d * p3;
    }

    double row(const std::uint8_t *p) const { return interp(p[-1], p[0], p[1], p[2]); }
};

struct Track {
    int x, y;
    Point prev{}, last{};
    // Template luma, spatial derivatives projected off the brightness/gain span.
    std::array<double, count> t{}, gx{}, gy{};
    double tt = 0, xx = 0, xy = 0, yy = 0, noise = 0;

    Track(int ix, int iy) : x(ix), y(iy) {
        if (x < radius + 2 || y < radius + 2 || x >= W - radius - 2 || y >= H - radius - 2) {
            std::exit(2);
        }
        double st = 0, sx = 0, sy = 0;
        for (int k = 0; k < count; ++k) {
            const int i = (y + k / diameter - radius) * W + x + k % diameter - radius;
            t[k] = frame[i];
            gx[k] = .5 * (int(frame[i + 1]) - int(frame[i - 1]));
            gy[k] = .5 * (int(frame[i + W]) - int(frame[i - W]));
            st += t[k];
            sx += gx[k];
            sy += gy[k];
        }
        double xt = 0, yt = 0;
        for (int k = 0; k < count; ++k) {
            t[k] -= st / count;
            gx[k] -= sx / count;
            gy[k] -= sy / count;
            tt += t[k] * t[k];
            xt += t[k] * gx[k];
            yt += t[k] * gy[k];
        }
        if (tt < 1) {
            return;
        }
        for (int k = 0; k < count; ++k) {
            gx[k] -= xt / tt * t[k];
            gy[k] -= yt / tt * t[k];
            xx += gx[k] * gx[k];
            xy += gx[k] * gy[k];
            yy += gy[k] * gy[k];
        }
        noise = std::sqrt(std::max(0., (xx + yy - std::hypot(xx - yy, 2 * xy)) * .5 / count));
    }

    Estimate align(Point d, bool cubic) const {
        constexpr int rounds = 14;
        const double det = xx * yy - xy * xy;
        if (noise < .4 || det < 1) {
            return {d, -1};
        }
        for (int n = 0; n < rounds; ++n) {
            const int ix = int(std::floor(d.x)), iy = int(std::floor(d.y));
            if (x + ix < radius + 1 || y + iy < radius + 1 || x + ix >= W - radius - 2 ||
                y + iy >= H - radius - 2) {
                return {d, -1};
            }
            const double fx = d.x - ix, fy = d.y - iy;
            Kernel a(fx), b(fy);
            double s = 0, s2 = 0, ts = 0, xs = 0, ys = 0;
            for (int j = 0; j < diameter; ++j) {
                auto p = frame.data() + (y + iy + j - radius) * W + x + ix - radius;
                for (int i = 0; i < diameter; ++i, ++p) {
                    const int k = j * diameter + i;
                    const double v =
                        cubic ? b.interp(a.row(p - W), a.row(p), a.row(p + W), a.row(p + 2 * W))
                              : (1 - fy) * ((1 - fx) * p[0] + fx * p[1]) +
                                    fy * ((1 - fx) * p[W] + fx * p[1 + W]);
                    s += v;
                    s2 += v * v;
                    ts += t[k] * v;
                    xs += gx[k] * v;
                    ys += gy[k] * v;
                }
            }
            const double rho = ts / std::sqrt(tt * std::max(1., s2 - s * s / count));
            const double gain = std::clamp(ts / tt, .25, 4.);
            const double dx = (xy * ys - yy * xs) / (det * gain);
            const double dy = (xy * xs - xx * ys) / (det * gain);
            if (dx * dx + dy * dy < 1e-6 || n == rounds - 1) {
                return {d, rho};
            }
            d.x += std::clamp(dx, -2., 2.);
            d.y += std::clamp(dy, -2., 2.);
        }
        return {d, -1};
    }

    Estimate follow(bool cubic) {
        Point guess{last.x + .8 * (last.x - prev.x), last.y + .8 * (last.y - prev.y)};
        Estimate e = align(guess, cubic);
        if (e.correlation < .75) {
            auto alt = align(last, cubic);
            if (alt.correlation > e.correlation) {
                e = alt;
            }
        }
        prev = last;
        if (e.correlation > .62 && std::hypot(e.d.x - guess.x, e.d.y - guess.y) < 8.) {
            last = e.d;
        } else {
            e.correlation = -1;
        }
        return e;
    }
};
} // namespace

int main(int argc, char **argv) {
    if (argc < 4 || (argc - 2) % 2) {
        std::fprintf(stderr, "usage: track startFrame x1 y1 [x2 y2 ...]\n");
        return 2;
    }
    const int start = std::atoi(argv[1]);
    std::vector<Track> cubic, linear;
    std::printf("frame,index,x,y,gradient,dx,dy,ncc,linear_x,linear_y,linear_ncc,mean\n");
    for (int f = start;; ++f) {
        auto size = std::fread(frame.data(), 1, N, stdin);
        if (!size) {
            return std::ferror(stdin) ? 1 : 0;
        }
        if (size != N) {
            return 1;
        }
        if (f == start) {
            for (int j = 2; j < argc; j += 2) {
                cubic.emplace_back(std::atoi(argv[j]), std::atoi(argv[j + 1]));
            }
            linear = cubic;
        }
        int total = 0, samples = 0;
        for (int y = 3; y < H; y += 7) {
            for (int x = 3; x < W; x += 7) {
                total += frame[y * W + x];
                ++samples;
            }
        }
        for (std::size_t k = 0; k < cubic.size(); ++k) {
            auto &t = cubic[k];
            auto a = t.follow(true);
            auto b = linear[k].follow(false);
            std::printf("%d,%zu,%d,%d,%.3f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.4f\n", f, k, t.x, t.y,
                        t.noise, a.d.x, a.d.y, a.correlation, b.d.x, b.d.y, b.correlation,
                        double(total) / samples);
        }
    }
}
