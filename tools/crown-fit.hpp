#pragma once
#include "survey-input.hpp"
#include <numeric>
#include <span>

// Offline fractional cover regression. Binned CART, fitted to residuals,
// supervised by 100 sub-cell height returns per 10 m ground footprint.
namespace source {
struct Sample {
    std::array<uint8_t, 12> feature;
    float reference{}, estimate{};
    int e{}, n{};
};

inline Sample observe(const Spectra &spec, int k, float h, float dx, float dy) {
    int green = spec.green[k], red = spec.red[k], nir = spec.nir[k], swir = spec.swir[k];
    float slope2 = dx * dx + dy * dy;
    float cosine = 1 / std::sqrt(1 + slope2);
    // Approximate sun direction from the metadata, UTM 32.
    float lit = std::max(0.f, (.736f - .114f * dx + .667f * dy) * cosine);
    auto q = [](float f) { return uint8_t(255 * clamp(f)); };
    int a = spec.nir[k - N], b = spec.nir[k + N], c = spec.nir[k + 1], d = spec.nir[k - 1];
    float variation = float(std::max({a, b, c, d}) - std::min({a, b, c, d})) / std::max(nir, 100);
    return {{q(index2(nir, red)), q(.5f + .5f * index2(nir, swir)),
             q(.5f + .5f * index2(green, red)), q(float(red) / 2000), q(float(green) / 2500),
             q(float(nir) / 8500), q(float(swir) / 4000), q(variation), q(h / 1200), q(cosine),
             q(lit), q(float(nir) / 8500 * (.4f + .736f * cosine) / (.4f + lit))}};
}

struct Regression {
    struct Node {
        float mean{};
        int cut{};
        int channel = -1;
    };

    static constexpr int rounds = 16, depth = 5;
    using Tree = std::array<Node, 2 << depth>;
    std::array<Tree, rounds> forest{};

    static float predict(const Tree &tree, const Sample &m) {
        int i = 1;
        while (tree[i].channel >= 0) {
            i = 2 * i + (m.feature[tree[i].channel] > tree[i].cut);
        }
        return tree[i].mean;
    }

    static void grow(Tree &tree, int id, std::span<Sample> rows) {
        struct Bin {
            float error{};
            int n{};
        };

        auto at = tree.data() + id;
        double total = 0;
        for (auto &r : rows) {
            total += r.reference - r.estimate;
        }
        at->mean = float(.24 * total / (rows.size() + 4));
        constexpr int minLeaf = 90;
        if (id >= 1 << depth || int(rows.size()) < 2 * minLeaf) {
            return;
        }
        Bin bins[12][256]{};
        for (auto &r : rows) {
            for (int j = 0; j < 12; ++j) {
                auto &b = bins[j][r.feature[j]];
                b.n++;
                b.error += r.reference - r.estimate;
            }
        }
        double best = total * total / rows.size() + .01;
        for (int j = 0; j < 12; ++j) {
            double low = 0;
            int n = 0;
            for (int x = 0; x < 255; ++x) {
                n += bins[j][x].n;
                low += bins[j][x].error;
                int right = int(rows.size()) - n;
                if (n < minLeaf || right < minLeaf) {
                    continue;
                }
                double score = low * low / n + (total - low) * (total - low) / right;
                if (score > best) {
                    best = score;
                    at->channel = j;
                    at->cut = x;
                }
            }
        }
        if (at->channel < 0) {
            return;
        }
        auto mid = std::partition(rows.begin(), rows.end(), [&](const Sample &row) {
            return row.feature[at->channel] <= at->cut;
        });
        grow(tree, 2 * id, rows.first(mid - rows.begin()));
        grow(tree, 2 * id + 1, rows.subspan(mid - rows.begin()));
    }

    void fit(std::vector<Sample> &src) {
        for (auto &tree : forest) {
            grow(tree, 1, src);
            for (auto &r : src) {
                r.estimate += predict(tree, r);
            }
        }
    }

    float cover(const Sample &r) const {
        float f = 0;
        for (auto &tree : forest) {
            f += predict(tree, r);
        }
        return clamp(f);
    }
};

inline Regression train(const Spectra &s, const Canopy &c) {
    // Use whole 510 m blocks for the validation fold so that neighbouring
    // returns of the same stand are not being randomly mixed.
    std::vector<Sample> training, validation;
    double waterGreen = 0, waterRed = 0, waterNir = 0;
    int water = 0;
    for (int y = 10; y < N - 19; y += 10) {
        for (int x = 10; x < N - 19; x += 10) {
            int i = y * N + x;
            int k = s.at(lidarX + x, lidarY + y);
            auto mean = [&](int p) {
                return (c.ground[p] + c.ground[p + 9] + c.ground[p + 9 * N] +
                        c.ground[p + 9 * N + 9]) *
                       .25f;
            };
            float h = mean(i) - 34.05f;
            if (h <= 1) {
                if (h >= -1) {
                    waterGreen += s.green[k];
                    waterRed += s.red[k];
                    waterNir += s.nir[k];
                    ++water;
                }
                continue;
            }
            float dx = (mean(i + 10) - mean(i - 10)) * .05f,
                  dy = (mean(i + 10 * N) - mean(i - 10 * N)) * .05f;
            if (h >= 1150 || std::abs(dx) + std::abs(dy) > 4 || !s.green[k]) {
                continue;
            }
            float density = 0;
            for (int v = 0; v < 10; ++v) {
                for (int u = 0; u < 10; ++u) {
                    density += smooth(2, 5, c.cover[i + v * N + u]);
                }
            }
            auto obs = observe(s, k, h, dx, dy);
            obs.reference = density * .01f;
            obs.e = x;
            obs.n = y;
            bool held = ((x / 510) * 3 + y / 510) % 5 == 2;
            (held ? validation : training).push_back(obs);
        }
    }
    if (validation.empty() || training.empty() || water < 100) {
        throw std::runtime_error("Unregistered surveys");
    }
    printf("Training %zu cells, holdout %zu. Reservoir mean R G NIR %.1f %.1f %.1f (%d cells)\n",
           training.size(), validation.size(), waterRed / water, waterGreen / water,
           waterNir / water, water);
    Regression model;
    model.fit(training);
    double sum = 0, sq = 0, absolute = 0, base = 0;
    for (auto &v : validation) {
        float err = model.cover(v) - v.reference;
        sum += err;
        absolute += std::abs(err);
        sq += err * err;
        double coarse =
            smooth(.45f, .85f, v.feature[0] / 255.f) * smooth(1.f, .55f, v.feature[8] / 255.f) -
            v.reference;
        base += coarse * coarse;
    }
    auto n = double(validation.size());
    printf("Canopy fraction held-out RMS %.4f vs NDVI/altitude %.4f, MAE %.4f, signed %+.4f\n",
           std::sqrt(sq / n), std::sqrt(base / n), absolute / n, sum / n);
    return model;
}
} // namespace source
