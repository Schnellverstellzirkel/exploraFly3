#include "shoreflora_bush.hpp"
#include "branches_private.hpp"
#include <cstdio>
#include <stdexcept>
#include <array>
#include <chrono>

using namespace fly;
using namespace fly::shore;

namespace {
constexpr int N = 224;
constexpr double pitch = 1.6 / N;

struct Screen {
    double x, y, u, v;
    bool leaf;
    double initial, light;
};

double snorm(uint32_t x) {
    return int16_t(x) / 32767.;
}

struct Model {
    Shrubs shape;
    branches::Library atlas;
    std::array<Screen, bushVertices> p;
    std::array<uint8_t, N * N> pixels;
    double raw, lit, initial;

    bool opaque(double x, double y) const {
        int u = int(x), v = int(y);
        if (u < 0 || v < 0 || u + 1 >= atlas.width || v + 1 >= atlas.width) {
            throw std::runtime_error("UV bound");
        }
        auto a = atlas.atlas.data() + 4 * (v * atlas.width + u) + 3;
        return std::lerp(
                   std::lerp(double(a[0]), double(a[4]), x - u),
                   std::lerp(double(a[4 * atlas.width]), double(a[4 * atlas.width + 4]), x - u),
                   y - v) >= 127.5;
    }

    void triangle(Screen a, Screen b, Screen c) {
        auto dx = b.x - a.x, dy = b.y - a.y, ex = c.x - a.x, ey = c.y - a.y;
        double det = dx * ey - dy * ex;
        if (std::abs(det) < 1.e-10) {
            return;
        }
        double inv = 1. / det;
        int left = int(std::max(0., std::min({a.x, b.x, c.x})));
        int bottom = int(std::max(0., std::min({a.y, b.y, c.y})));
        int right = int(std::min(N - 1., std::max({a.x, b.x, c.x})));
        int top = int(std::min(N - 1., std::max({a.y, b.y, c.y})));
        for (int y = bottom; y <= top; ++y) {
            for (int x = left; x <= right; ++x) {
                double px = x + .5 - a.x, py = y + .5 - a.y;
                double s = (px * ey - py * ex) * inv;
                double t = (py * dx - px * dy) * inv;
                if (s < 0. || t < 0. || s + t > 1.) {
                    continue;
                }
                double u = (1. - s - t) * a.u + s * b.u + t * c.u;
                double v = (1. - s - t) * a.v + s * b.v + t * c.v;
                if (!a.leaf || opaque(u, v)) {
                    pixels[y * N + x] = 1;
                    double weight = a.leaf ? 1. : .5;
                    raw += weight;
                    lit += weight * ((1. - s - t) * a.light + s * b.light + t * c.light);
                    initial += weight * ((1. - s - t) * a.initial + s * b.initial + t * c.initial);
                }
            }
        }
    }

    struct Stats {
        double area, width, height, centre, projected, initial, light;
    };

    Stats sample(int variant, double azimuth, double theta) {
        auto axis = orientation(azimuth, theta);
        pixels.fill(0);
        raw = lit = initial = 0.;
        for (int i = 0; i < bushVertices; ++i) {
            auto a = shape.vertices[variant * bushVertices + i];
            V3 q{1.5 * snorm(a.xy), 1.5 * snorm(a.xy >> 16), 1.125 * snorm(a.heightLight)};
            q.z = std::max(q.z, 0.);
            bool leaf = int8_t(a.normalTint >> 24) > 0;
            V3 incoming = axis.forward;
            bool tall = (variant & 8) != 0;
            V3 radii{1. / .41, 1. / .41, 1. / (tall ? .32 : .22)};
            auto ray = hadamard(incoming, radii);
            auto from = hadamard(q - zenith * (tall ? .34 : .24), radii);
            from = from / std::max(1., length(from));
            double A = norm2(ray), B = dot(ray, from);
            double d = (std::sqrt(std::max(0., B * B + A * (1. - norm2(from)))) - B) / A;
            double first = std::exp2(-(tall ? 3.0 : 4.3) * d);
            double z = incoming.z;
            double light =
                std::lerp(first, 1., tall ? .04 + z * (.68 - .51 * z) : .11 + z * (.72 - .61 * z));
            if (variant >= bushes && leaf) {
                double path = 0.;
                V3 scale{1., 1., .20 / .14};
                auto dir = hadamard(incoming, scale);
                double l = length(dir);
                dir = dir / l;
                for (int j = 0; j < stems; ++j) {
                    V3 off = hadamard(shape.centres[variant * stems + j].xyz() - q, scale);
                    double fwd = dot(dir, off);
                    double radius = std::sqrt(std::max(0., .20 * .20 - norm2(off) + fwd * fwd));
                    double cut = j == i / (bushVertices / stems) ? .124 * z : 0.;
                    path += std::max(0., fwd + radius - cut) - std::max(0., fwd - radius - cut);
                }
                double k = 3.2 + z * (1.92 * z - 1.68);
                first = std::exp2(-k * path / l);
                light = .022 + .978 * first;
            }
            auto uv = [](uint32_t val) {
                return (val & 65535u) * (branches::Library::width / 65535.) - .5;
            };
            p[i] = {dot(q, axis.right) / pitch + N * .5,
                    dot(q - zenith * .33, axis.up) / pitch + N * .5,
                    uv(a.uv),
                    uv(a.uv >> 16),
                    leaf,
                    first,
                    light};
        }
        auto &idx = shape.indices;
        for (int i = 0; i < bushIndices; i += 3) {
            for (int j = 0; j < 3; ++j) {
                if (idx[i + j] >= bushVertices) {
                    throw std::runtime_error("index");
                }
            }
            triangle(p[idx[i]], p[idx[i + 1]], p[idx[i + 2]]);
        }
        double x2 = 0., y2 = 0., cy = 0., count = 0.;
        for (int i = 0; i < N * N; ++i) {
            if (pixels[i]) {
                if (i % N == 0 || i % N == N - 1 || i / N == 0 || i / N == N - 1) {
                    throw std::runtime_error("projection crop");
                }
                double x = (i % N + .5 - N * .5) * pitch, y = (i / N + .5 - N * .5) * pitch;
                x2 += x * x;
                y2 += y * y;
                cy += y;
                ++count;
            }
        }
        cy /= count;
        return {count * pitch * pitch,
                2. * std::sqrt(x2 / count),
                2. * std::sqrt(y2 / count - cy * cy),
                cy + .33 * std::cos(theta),
                raw * pitch * pitch,
                initial * pitch * pitch,
                lit * pitch * pitch};
    }
};

// Fit the primary and companion shadow models against independent ray
// projections. Downsample to 56² for the more distant receivers.
constexpr int samples = 56;

struct Observation {
    double angle;
    std::array<std::array<float, 2>, stems> centre;
    std::array<uint8_t, samples * samples> counts;
};

using Observations = std::vector<Observation>;

void observe(Observations &data, const Model &m, int variant, double azimuth, double theta) {
    auto o = orientation(azimuth, theta);
    auto &view = data.emplace_back();
    view.angle = theta;
    for (int j = 0; j < stems; ++j) {
        auto p = m.shape.centres[variant * stems + j].xyz() - zenith * .33;
        view.centre[j] = {float(dot(p, o.right)), float(dot(p, o.up))};
    }
    static_assert(N == samples * 4);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            view.counts[y / 4 * samples + x / 4] += m.pixels[y * N + x];
        }
    }
}

struct Score {
    double cost = 1.e6, rms = 0., area = 0., r = 0., z = 0., k = 0.;
};

Score fit(const Observations &data, double a, double b, int low, int high, bool whole = false,
          bool print = false, bool angular = false, bool dwarf = false) {
    // At a fixed projected radius, accumulate a histogram of chord lengths
    // and ground-truth coverage. All trial densities share this histogram.
    struct Bin {
        int count = 0, cover = 0;
    };

    static constexpr int bins = 1024;
    std::array<std::array<Bin, bins>, 7> hist{};
    double squared = 0., mask = 0.;
    std::array<double, 7> areas{};
    for (auto &view : data) {
        int angle = int(view.angle * 12. / pi + .5);
        double h = std::hypot(a * std::sin(view.angle), b * std::cos(view.angle));
        double span = 2. * a * b / h;
        double scale = 1.6 / samples;
        std::array<float, samples * samples> depth{};
        for (int i = 0; i < (whole ? 1 : stems); i++) {
            double px = whole ? 0. : view.centre[i][0];
            double py = whole ? (b - .31) * std::cos(view.angle) : view.centre[i][1];
            int x0 = std::max(0, int(samples * .5 + (px - a) / scale)),
                x1 = std::min(samples, int(samples * .5 + (px + a) / scale + 1));
            int y0 = std::max(0, int(samples * .5 + (py - h) / scale)),
                y1 = std::min(samples, int(samples * .5 + (py + h) / scale + 1));
            for (int y = y0; y < y1; ++y) {
                double v = ((y + .5 - samples * .5) * scale - py) / h;
                for (int x = x0; x < x1; ++x) {
                    double u = ((x + .5 - samples * .5) * scale - px) / a;
                    depth[y * samples + x] +=
                        float(span * std::sqrt(std::max(0., 1. - u * u - v * v)));
                }
            }
        }
        for (int i = 0; i < samples * samples; ++i) {
            auto &bin = hist[angle][std::min(bins - 1, int(depth[i] * 256 + .5f))];
            int count = view.counts[i];
            ++bin.count;
            bin.cover += count;
            squared += count * count / 256.;
            mask += count / 16.;
            areas[angle] += count / 16.;
        }
    }
    Score best;
    std::array<double, 7> minErr{1., 1., 1., 1., 1., 1., 1.}, densities{};
    for (int j = low; j <= high; ++j) {
        double density = j * .1;
        double square = squared, bias = 0.;
        std::array<double, 7> coverage{};
        for (int i = 1; i < bins; ++i) {
            for (int l = 0; l < 7; ++l) {
                double mu = std::pow(std::sin(l * pi / 12.), 2);
                double k = dwarf    ? 3.2 + std::sqrt(mu) * (1.92 * std::sqrt(mu) - 1.68)
                           : b > .3 ? 2.11 + mu * (.82 * mu - .55)
                                    : 3.18 + mu * (1.47 * mu - .83);
                double opacity = 1. - std::exp2(-(angular ? k : density) * i / 256.);
                auto p = hist[l][i];
                coverage[l] += p.count * opacity;
                square += opacity * (p.count * opacity - p.cover / 8.);
            }
        }
        for (int l = 0; l < 7; ++l) {
            double e = std::pow(coverage[l] / areas[l] - 1., 2.);
            if (e < minErr[l]) {
                densities[l] = density;
                minErr[l] = e;
            }
            bias += e;
        }
        double cost = square / mask + 3. * bias / 7.;
        if (cost < best.cost) {
            best = {cost, std::sqrt(square / mask), std::sqrt(bias / 7.), a, b, density};
        }
    }
    if (print) {
        printf("fit k");
        for (double d : densities) {
            printf(" %.1f", d);
        }
        putchar('\n');
    }
    return best;
}

void describe(const char *what, const Score &s) {
    printf("%s radius %.3f height %.3f density %.1f normalized silhouette %.4f, relative area RMS "
           "%.3f%%\n",
           what, s.r, s.z, s.k, s.rms, s.area * 100.);
}

// Exact projected cross section of a uniform absorbing ellipsoid in
// parallel light. Evaluate extinction over the normalized radius.
double projected(double az, double a, double b, double attenuation) {
    double y = std::hypot(a * std::sin(az), b * std::cos(az));
    double tau = 2. * a * b / y * attenuation;
    return pi * a * y * (1. - 2. * (1. - (1. + tau) * std::exp(-tau)) / (tau * tau));
}
} // namespace

int main(int argc, char **) try {
    Model m{};
    auto start = std::chrono::steady_clock::now();
    m.shape = coppice();
    auto elapsed = std::chrono::steady_clock::now() - start;
    branches::detail::makeAtlas(m.atlas);
    printf("%d variants %d vertices %d triangles %zu bytes, %.3f ms build\n", forms, bushVertices,
           bushIndices / 3, sizeof m.shape,
           std::chrono::duration<double, std::milli>(elapsed).count());
    double bound = 0.;
    for (int variant = 0; variant < forms; ++variant) {
        for (int i = 0; i < bushVertices; ++i) {
            auto a = m.shape.vertices[variant * bushVertices + i];
            V3 q{1.5 * snorm(a.xy), 1.5 * snorm(a.xy >> 16), 1.125 * snorm(a.heightLight)};
            auto r = length(q - zenith * ((variant & 8) != 0 ? .34 : .24)) + .152 * q.z * q.z;
            bound = std::max(bound, r);
        }
    }
    printf("Worst normalized projected radius plus wind %.4f\n", bound);
    if (bound > maskSpan * .5 * (1. - 2. / maskSide)) {
        throw std::runtime_error("shadow projection clipped");
    }
    for (int form = 0; form < forms / 8; ++form) {
        bool dwarf = form == 2, tall = form == 1;
        double angles[7][2]{};
        Observations sets[2];
        double energy = 0.;
        for (int angle = 0; angle <= 6; ++angle) {
            double width = 0., height = 0., centre = 0., raw = 0., initial = 0., light = 0.;
            for (int i = 0; i < 8; ++i) {
                for (int a = 0; a < 6; ++a) {
                    auto k = m.sample(form * 8 + i, a * pi / 3. + i * .013, angle * pi / 12.);
                    observe(sets[a % 2], m, form * 8 + i, a * pi / 3. + i * .013, angle * pi / 12.);
                    angles[angle][a % 2] += k.area / 24.;
                    width += k.width / 48.;
                    height += k.height / 48.;
                    centre += k.centre / 48.;
                    raw += k.projected / 48.;
                    initial += k.initial / 48.;
                    light += k.light / 48.;
                }
            }
            double approx = projected(angle * pi / 12., .41, tall ? .32 : .22,
                                      (tall ? 3.0 : 4.3) * std::log(2.));
            printf("%s %2d degrees area %.4f/%.4f sigma_r x2 %.4f/%.4f centre %.4f model %.4f\n",
                   dwarf  ? "dwarf"
                   : tall ? "tall"
                          : "low",
                   angle * 15, angles[angle][0], angles[angle][1], width, height, centre, approx);
            double expected = (angles[angle][0] + angles[angle][1]) * .5;
            printf("   relative flux  unattenuated %.4f  chord %.4f  fitted %.4f\n", raw / expected,
                   initial / expected, light / expected);
            energy += std::pow(light / expected - 1., 2);
        }
        int d = tall ? 30 : 43;
        describe("single", fit(sets[1], .41, tall ? .32 : .22, d, d, true));
        auto fitted = dwarf ? fit(sets[1], .20, .14, 31, 31, false, false, true, true)
                            : fit(sets[1], .2, tall ? .32 : .20, tall ? 21 : 33, tall ? 21 : 33,
                                  false, false, true);
        describe("six angular", fitted);
        if (fitted.area > .035 || fitted.rms > .455) {
            throw std::runtime_error("shadow moments drift");
        }
        if (argc > 1) {
            Score match;
            for (int h = 12; h <= 32; h += 2) {
                for (int r = 12; r <= 30; r += 2) {
                    auto trial = fit(sets[0], r * .01, h * .01, 12, 100);
                    if (trial.cost < match.cost) {
                        match = trial;
                    }
                }
            }
            describe("six training", match);
            fit(sets[0], match.r, match.z, 12, 100, false, true);
            int k = int(match.k * 10 + .5);
            describe("six held out", fit(sets[1], match.r, match.z, k, k));
        }
        auto evaluateProfile = [&] {
            auto score = [&](double a, double b, double density, int partition) {
                double e2 = 0.;
                for (int angle = 0; angle <= 6; ++angle) {
                    auto delta = projected(angle * pi / 12., a, b, density * std::log(2.)) /
                                     angles[angle][partition] -
                                 1.;
                    e2 += delta * delta;
                }
                return std::sqrt(e2 / 7.);
            };
            double best = 1.e10, aa = .41, bb = tall ? .32 : .22, dd = 0.;
            for (int k = 12; k <= 100; ++k) {
                auto e = score(aa, bb, k * .1, 0);
                if (e < best) {
                    best = e;
                    dd = k * .1;
                }
            }
            printf(
                "fit %.2f %.2f %.2f training RMS %.3f%% held-out RMS %.3f%% initial RMS %.3f%%\n",
                aa, bb, dd, 100. * best, 100. * score(aa, bb, dd, 1),
                100. * score(.425, tall ? .37 : .265, 2.9, 1));
            if (score(aa, bb, tall ? 3.0 : 4.3, 1) > .05) {
                throw std::runtime_error("crown extinction drift");
            }
        };
        if (!dwarf) {
            evaluateProfile();
        }
        // All azimuths and elevations of this partition are interleaved
        // with the initial directions, so an opposite ray cannot recur.
        double test = 0.;
        for (int angle = 0; angle < 6; ++angle) {
            double area = 0., light = 0.;
            for (int i = 0; i < 8; ++i) {
                for (int a = 0; a < 6; ++a) {
                    auto k = m.sample(form * 8 + i, (a + .5) * pi / 3. + i * .013,
                                      (angle + .5) * pi / 12.);
                    area += k.area;
                    light += k.light;
                }
            }
            test += std::pow(light / area - 1., 2);
        }
        printf("flux RMS %.3f%%, interleaved angular test %.3f%%\n", 100. * std::sqrt(energy / 7.),
               100. * std::sqrt(test / 6.));
        if (std::sqrt(test / 6.) > .06) {
            throw std::runtime_error("beam energy drift");
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
