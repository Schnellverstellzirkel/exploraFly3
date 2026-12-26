#pragma once
#include "regional-source.hpp"

// Contains modified Copernicus Sentinel data 2026 and USGS elevation data.
namespace regional {

// A true water index alone also finds shaded rocks and isolated ponds.
// Keep the dominant, edge-to-edge, four-connected component. This is a
// separate operation from the engine's elevated closed-basin detector.
inline std::vector<uint8_t> channel(const std::vector<float> &z, const char *green,
                                    const char *nir) {
    Projection<gridSide> points({38.259, -109.987}, 12);
    auto sensor = [](const char *name) {
        return readSurvey<uint16_t>(name, 10980, 10980, 6144, 4096, 4836, 5120);
    };
    auto g = sensor(green), ir = sensor(nir);
    std::vector<uint8_t> wet(z.size());
    size_t candidates = 0;
    for (size_t p = 0; p < z.size(); ++p) {
        if (z[p] >= 1202.) {
            continue;
        }
        auto q = points[p];
        auto x = (q.e - 499980.) * .1 - .5 - 6144, y = (4300020. - q.n) * .1 - .5 - 4096;
        if (g.at(x, y) > ir.at(x, y)) {
            wet[p] = 1;
            ++candidates;
        }
    }
    std::vector<int> best, queue;
    for (int k = 0; k < fly::gridArea; ++k) {
        if (wet[k] != 1) {
            continue;
        }
        queue.clear();
        queue.push_back(k);
        wet[k] = 0;
        auto add = [&](int p) {
            if (wet[p]) {
                wet[p] = 0;
                queue.push_back(p);
            }
        };
        for (size_t i = 0; i < queue.size(); ++i) {
            int p = queue[i];
            if (p % gridSide) {
                add(p - 1);
            }
            if (p % gridSide < gridSide - 1) {
                add(p + 1);
            }
            if (p >= gridSide) {
                add(p - gridSide);
            }
            if (p < fly::gridArea - gridSide) {
                add(p + gridSide);
            }
        }
        if (queue.size() > best.size()) {
            best.swap(queue);
        }
    }
    int edges = 0;
    for (int k : best) {
        wet[k] = 1;
        if (k % gridSide == gridSide - 1) {
            edges |= 1;
        }
        if (k >= fly::gridArea - gridSide) {
            edges |= 2;
        }
        if (k < gridSide) {
            edges |= 4;
        }
    }
    std::printf("NDWI channel · %zu of %zu candidates · contact mask %d\n", best.size(), candidates,
                edges);
    if (best.size() < 100000 || best.size() < candidates * .95 || edges != 7) {
        throw std::runtime_error("Regional river disconnected");
    }
    return wet;
}

// The destination has a planar water surface. Flatten the measured channel
// and its surroundings together, keeping local bank heights. Fit the local
// water datum by a normalized convolution, giving nearly flat samples higher
// precision than mixed relief at the bank. Use a second broader kernel to
// extend the fit onto dry land before blending to the regional datum.
inline Survey stage(const std::vector<float> &z, const std::vector<uint8_t> &wet) {
    constexpr int stride = 8, n = gridSide / stride + 1;

    struct Moment {
        double elevation = 0., weight = 0.;

        void add(Moment a, double w) {
            elevation += w * a.elevation;
            weight += w * a.weight;
        }

        double mean(double prior, double value) const {
            return (elevation + prior * value) / (weight + prior);
        }
    };

    std::vector<Moment> density(n * n);
    for (int y = 1; y < gridSide - 1; ++y) {
        for (int x = 1; x < gridSide - 1; ++x) {
            int k = y * gridSide + x;
            if (!wet[k]) {
                continue;
            }
            double dx = z[k + 1] - z[k - 1], dy = z[k + gridSide] - z[k - gridSide];
            double w = 1. / (1. + 100. * (dx * dx + dy * dy));
            int p = (y / stride) * n + x / stride;
            double u = double(x % stride) / stride, v = double(y % stride) / stride;
            Moment m = {z[k] - 1185., 1.};
            density[p].add(m, w * (1. - u) * (1. - v));
            density[p + 1].add(m, w * u * (1. - v));
            density[p + n].add(m, w * (1. - u) * v);
            density[p + n + 1].add(m, w * u * v);
        }
    }
    auto convolve = [&](int radius, double sigma) {
        std::vector<Moment> a(n * n), b(n * n);
        for (int d = -radius; d <= radius; ++d) {
            double w = std::exp(-.5 * d * d / (sigma * sigma));
            for (int j = 0; j < n; ++j) {
                for (int i = std::max(0, -d); i < std::min(n, n - d); ++i) {
                    int k = j * n + i;
                    a[k].add(density[k + d], w);
                }
            }
        }
        for (int d = -radius; d <= radius; ++d) {
            double w = std::exp(-.5 * d * d / (sigma * sigma));
            for (int k = std::max(0, -d) * n; k < std::min(n, n - d) * n; ++k) {
                b[k].add(a[k + d * n], w);
            }
        }
        return b;
    };
    auto close = convolve(5, 1.25), far = convolve(30, 6.);
    Survey datum(n, n);
    for (int k = 0; k < n * n; ++k) {
        datum.z[k] = float(close[k].mean(.3, far[k].mean(4., 0.)));
    }
    return datum;
}

inline void canyonChannel(std::vector<float> &z, const char *green, const char *nir) {
    auto wet = channel(z, green, nir);
    auto datum = stage(z, wet);
    // A subaqueous bed is missing from the measured water-surface DTM.
    // Approximate a tapered cross section using Euclidean bank distance.
    auto depth = [&](int x, int y) {
        int nearest = 13 * 13;
        for (int j = std::max(-12, -y); j <= std::min(12, gridSide - 1 - y); ++j) {
            if (j * j >= nearest) {
                continue;
            }
            int k = (y + j) * gridSide + x;
            for (int i = std::max(-12, -x); i <= std::min(12, gridSide - 1 - x); ++i) {
                if (!wet[k + i]) {
                    nearest = std::min(nearest, i * i + j * j);
                }
            }
        }
        return .9 * (std::sqrt(nearest) - .5);
    };
    double total = 0., maximum = 0.;
    size_t water = 0, floor = 0;
    for (int y = 0; y < gridSide; ++y) {
        for (int x = 0; x < gridSide; ++x) {
            int k = y * gridSide + x;
            int p = (y / 8) * datum.w + x / 8;
            double u = double(x % 8) / 8., v = double(y % 8) / 8.;
            auto row = [&](int q) { return std::lerp(datum.z[q], datum.z[q + 1], u); };
            double correction = std::lerp(row(p), row(p + datum.w), v);
            double h = z[k] - 1185. - correction;
            if (wet[k]) {
                double d = depth(x, y);
                h = -d;
                total += d;
                maximum = std::max(maximum, d);
                ++water;
            } else if (h < .125) {
                ++floor;
                h = .125;
            }
            z[k] = float(h);
        }
    }
    std::printf("Regional channel · mean depth %.3f m · peak %.3f m · dry floor %zu\n",
                total / water, maximum, floor);
}
} // namespace regional
