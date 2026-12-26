// Measure both sides of the dark canopy arch. Fit x(y) on each frame to
// avoid drift during the long bank reversals. No time-domain priors.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr int W = 1024, H = 576, N = W * H;
static std::uint8_t frame[N];
constexpr int centre = 240, half = 176, count = 2 * half + 1;

struct Peak {
    double x, weight;
};

struct Arch {
    std::array<double, 4> c{};
    double rms{};
    int support{};

    double at(double y) const {
        double u = (y - centre) / half;
        return ((c[3] * u + c[2]) * u + c[1]) * u + c[0];
    }
};

Peak edge(int y, bool right, double centreGuess) {
    auto *p = frame + y * W;
    int lo = right ? int(centreGuess) + 53 : 110;
    int hi = right ? int(centreGuess) + 107 : 320 + std::max(0, (y - 96) / 2);
    lo = std::clamp(lo, 100, 590);
    hi = std::clamp(hi, 101, 595);
    double best = 1;
    int i = -1;
    int sign = right ? -1 : 1;
    for (int x = lo; x <= hi; ++x) {
        int contrast = sign * (p[x - 2] + p[x - 1] - p[x + 1] - p[x + 2]);
        if (contrast < 24) {
            continue;
        }
        int dark = (p[x + sign * 7] + p[x + sign * 14] + p[x + sign * 21] + p[x + sign * 28] +
                    p[x + sign * 35] + p[x + sign * 42]) /
                   6;
        int surround =
            (p[x - sign * 17] + p[x - sign * 24] + p[x - sign * 31] + p[x - sign * 38]) / 4;
        double score = contrast * .5 + .35 * std::clamp(surround - dark, 0, 145) -
                       1.4 * std::max(0, dark - 60);
        if (score > best) {
            i = x;
            best = score;
        }
    }
    if (i < 0) {
        return {0, 0};
    }
    double x = 0, w = 0;
    for (int j = i - 2; j <= i + 2; ++j) {
        double gradient = std::max(0, sign * (int(p[j - 1]) - p[j + 1]));
        x += j * gradient;
        w += gradient;
    }
    return {x / std::max(w, 1.), std::clamp((best - 10.) / 90., 0., 1.)};
}

Arch fit(bool right, const Arch &left) {
    Arch result;
    std::array<Peak, count> p{};
    for (int j = 0; j < count; ++j) {
        int y = centre - half + j;
        p[j] = edge(y, right, left.at(y));
    }
    for (double limit : {1000., 20., 8., 3., 1.5, 1.5}) {
        double a[4][5]{};
        for (int j = 0; j < count; ++j) {
            const double u = double(j - half) / half;
            double d = (p[j].x - result.at(centre - half + j)) / limit;
            double weight = p[j].weight / (1 + d * d);
            double b[4] = {1., u, u * u, u * u * u};
            for (int k = 0; k < 4; ++k) {
                double m = b[k] * weight;
                for (int l = 0; l < 4; ++l) {
                    a[k][l] += m * b[l];
                }
                a[k][4] += m * p[j].x;
            }
        }
        // Positive Gram matrix. An unsupported curve is explicitly invalid.
        for (int k = 0; k < 4; ++k) {
            const double pivot = a[k][k];
            if (pivot < 1.e-6) {
                return {};
            }
            for (int l = k + 1; l <= 4; ++l) {
                a[k][l] /= pivot;
            }
            for (int i = 0; i < 4; ++i) {
                if (i == k) {
                    continue;
                }
                for (int l = k + 1; l <= 4; ++l) {
                    a[i][l] -= a[i][k] * a[k][l];
                }
            }
        }
        for (int k = 0; k < 4; ++k) {
            result.c[k] = a[k][4];
        }
    }
    for (int j = 0; j < count; ++j) {
        const double d = p[j].x - result.at(centre - half + j);
        if (p[j].weight > .15 && std::abs(d) < 2) {
            ++result.support;
            result.rms += d * d;
        }
    }
    result.rms = std::sqrt(result.rms / std::max(1, result.support));
    return result;
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        return 2;
    }
    std::printf("frame,left,slopeL,curvatureL,cubicL,nL,errorL,right,slopeR,curvatureR,cubicR,nR,"
                "errorR,mean\n");
    for (int f = std::atoi(argv[1]);; ++f) {
        auto size = std::fread(frame, 1, N, stdin);
        if (!size) {
            return std::ferror(stdin) ? 1 : 0;
        }
        if (size != N) {
            return 1;
        }
        auto left = fit(false, {}), right = fit(true, left);
        std::printf("%d", f);
        for (auto a : {left, right}) {
            std::printf(",%.5f,%.6f,%.5f,%.5f,%d,%.5f", a.c[0], a.c[1] / half, a.c[2], a.c[3],
                        a.support, a.rms);
        }
        int total = 0, samples = 0;
        for (int y = 3; y < H; y += 7) {
            for (int x = 3; x < W; x += 7) {
                total += frame[y * W + x];
                ++samples;
            }
        }
        std::printf(",%.4f\n", double(total) / samples);
    }
}
