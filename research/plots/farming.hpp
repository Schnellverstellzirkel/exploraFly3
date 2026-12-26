#pragma once
#include "photometry.hpp"
#include <numeric>
#include <tuple>

namespace farm {
struct Core {
    int face{}, cell{};
    float purity{}, rise{};
    Bands summer{}, early{}, mid{};
    V3 colour{};
    int group{};
};

struct Edge {
    int a, b;
    float cost;
};

struct Fields {
    Map<uint16_t> face;
    Map<uint8_t> confidence;
    std::vector<Core> cores;
    std::vector<int> lookup;
    std::vector<Edge> edges;

    Fields(const char *contours = ".cache/plots/fields.tsv",
           const char *roads = ".cache/lanes/olden-metric.tsv",
           const char *buildings = "assets/olden.efb")
        : face(readContours(contours)), confidence(N * N), lookup(side * side, -1) {
        cutRoads(face, roads);
        cutBuildings(face, buildings);
        source::Canopy canopy;
        const Spectrum early(Date::june6), mid(Date::july1), summer;
        for (int y = 2; y < N - 2; ++y) {
            for (int x = 2; x < N - 2; ++x) {
                int k = N * y + x;
                if (!face[k]) {
                    continue;
                }
                const auto &h = canopy.ground;
                auto slope = [&](int step) { return .25f * (h[k + 2 * step] - h[k - 2 * step]); };
                auto bend = [&](int step) {
                    return std::abs(h[k + step] - 2 * h[k] + h[k - step]);
                };
                float level = source::smooth(34.15f, 35.f, h[k]);
                float shortGrowth = source::smooth(.65f, .22f, canopy.cover[k]);
                float lowGrade = source::smooth(.76f, .40f, std::hypot(slope(1), slope(N)));
                float smoothSoil = source::smooth(.16f, .046f, .25f * (bend(1) + bend(N)));
                float usable = level * shortGrowth * lowGrade * smoothSoil;
                confidence[k] = uint8_t(255.f * usable + .5f);
            }
        }
        // The spectral measurements are integrals on 10 m squares. Infer
        // their purity at native airborne resolution, including small yards,
        // holes, roads and forest strips excluded by the 1:50k map.
        for (int y = 10; y < N - 10; y += 10) {
            for (int x = 10; x < N - 10; x += 10) {
                int centre = (y + 5) * N + x + 5;
                if (!face[centre]) {
                    continue;
                }
                int open = 0;
                double low = 0;
                for (int j = 0; j < 10; j++) {
                    for (int i = 0; i < 10; i++) {
                        int k = N * (y + j) + x + i;
                        if (face[k] != face[centre]) {
                            continue;
                        }
                        open += confidence[k];
                        low += confidence[k] * std::min(.2f, canopy.cover[k]);
                    }
                }
                if (open < 255 * 55) {
                    continue;
                }
                auto peak = summer.at(x, y);
                if (!peak.blue || !peak.green || !peak.red || peak.nir < 1200) {
                    continue;
                }
                int index = side * (y / 10) + (x / 10);
                lookup[index] = int(cores.size());
                cores.push_back({face[centre], index, float(open) / 25500.f, float(low / open),
                                 peak, early.at(x, y), mid.at(x, y), grassRGB(peak)});
            }
        }
        if (cores.empty()) {
            throw std::runtime_error("No overlap between farm and surface surveys");
        }
    }

    // Large N50 polygons may contain several separate, differently managed
    // grass fields. Infer their boundaries with a sparse graph in the sensor
    // grid. The RGB observations used to test the reconstruction are absent
    // from the graph, including their red band. Earlier growth and biomass
    // variation separate fields that may look alike on the final pass.
    void connect(bool temporal = true) {
        edges.clear();
        for (size_t a = 0; a < cores.size(); ++a) {
            const Core &p = cores[a];
            int x = p.cell % side * 10 + 5, y = p.cell / side * 10 + 5;
            for (auto delta : {1, side}) {
                int b = lookup[p.cell + delta];
                if (b < 0) {
                    continue;
                }
                const Core &q = cores[b];
                if (p.face != q.face) {
                    continue;
                }
                int step = delta == 1 ? 1 : N;
                bool separated = false;
                for (int s = 0; s < 10; s++) {
                    int k = y * N + x + s * step;
                    if (!face[k] || (!confidence[k] && !confidence[k + step])) {
                        separated = true;
                    }
                }
                if (separated) {
                    continue;
                }
                auto square = [](float v) { return v * v; };
                float d = square(.0001f * (p.summer.nir - q.summer.nir));
                if (temporal) {
                    d += .5f * (square(.0001f * (p.early.nir - q.early.nir)) +
                                square(.0001f * (p.mid.nir - q.mid.nir)));
                    d += .125f * (square(p.early.growth() - q.early.growth()) +
                                  square(p.mid.growth() - q.mid.growth()));
                    d += square(p.rise - q.rise);
                }
                edges.push_back({int(a), b, std::sqrt(d)});
            }
        }
        std::sort(edges.begin(), edges.end(), [](auto p, auto q) {
            return std::tie(p.cost, p.a, p.b) < std::tie(q.cost, q.a, q.b);
        });
    }

    // Felzenszwalb-Huttenlocher internal difference criterion. A minimum
    // component pass never bridges a road or a blocked woodland passage.
    int group(float scale, int minimum) {
        std::vector<int> parent(cores.size()), area(cores.size(), 1);
        std::vector<float> internal(cores.size());
        std::iota(parent.begin(), parent.end(), 0);
        auto root = [&](int a) {
            while (parent[a] != a) {
                parent[a] = parent[parent[a]];
                a = parent[a];
            }
            return a;
        };
        for (int pass = 0; pass < 2; ++pass) {
            for (auto e : edges) {
                int x = root(e.a), y = root(e.b);
                if (x == y) {
                    continue;
                }
                if (area[x] < area[y]) {
                    std::swap(x, y);
                }
                bool join = pass ? area[y] < minimum
                                 : e.cost <= std::min(internal[x] + scale / area[x],
                                                      internal[y] + scale / area[y]);
                if (join) {
                    parent[y] = x;
                    area[x] += area[y];
                    internal[x] = e.cost;
                }
            }
        }
        int count = 0;
        for (int i = 0; i < int(cores.size()); i++) {
            int r = root(i);
            cores[i].group = area[r] >= minimum ? r : -1;
            count += r == i && area[r] >= minimum;
        }
        return count;
    }
};

struct Average {
    double mass{};
    V3 integral{};

    void add(V3 observation, double weight) {
        mass += weight;
        integral += observation * weight;
    }

    V3 mean() const { return mass > 0 ? integral / mass : V3{}; }
};

inline bool pure(const Core &c) {
    return c.purity >= .88f && c.summer.nir >= 1800;
}

inline int fold(const Core &sample, int block = 3) {
    int x = sample.cell % side, y = sample.cell / side;
    return ((x / block) * 3 + y / block) % 5;
}

struct Albedo {
    double mass{};
    V3 value{};
};

inline float confidence(const Core &c) {
    // Reject heavily mixed or occluded spectra from the estimate.
    return source::smooth(.55f, .94f, c.purity) * source::smooth(.32f, .59f, c.summer.growth()) *
           source::smooth(1200.f, 2400.f, c.summer.nir);
}

inline std::vector<Albedo> fit(const Fields &field, int held = -1, bool faces = false,
                               int block = 3) {
    std::vector<Average> totals(faces ? 65536 : field.cores.size());
    std::vector<Albedo> model(totals.size());
    for (int pass = 0; pass < 2; pass++) {
        std::fill(totals.begin(), totals.end(), Average{});
        for (auto &c : field.cores) {
            int i = faces ? c.face : c.group;
            if (i < 0 || fold(c, block) == held) {
                continue;
            }
            float w = confidence(c);
            if (w <= 0) {
                continue;
            }
            if (pass) {
                w *= float(
                    std::min(1., .02 / std::max(1e-8, fly::length(c.colour - model[i].value))));
            }
            totals[i].add(c.colour, w);
        }
        for (size_t i = 0; i < totals.size(); i++) {
            model[i] = {totals[i].mass, totals[i].mean()};
        }
    }
    return model;
}

// A weighted ridge model per 10 m sample follows real differences in
// growth within a management unit. The three NIR measurements and the
// two earlier NDVI measurements are the predictors. Centring them on
// the query means the intercept is the desired colour. The other dates
// receive less weight than the current one. Partial pooling to the robust
// field estimate keeps the solution defined even for isolated queries.
inline Albedo guided(const Fields &field, std::span<const Albedo> model, const Core &target,
                     int held = -1, int block = 3, int radius = 4, double penalty = .005,
                     double pull = .0625) {
    constexpr int n = 5;
    double gram[n][n] = {}, centre[n] = {};
    V3 product[n] = {};
    auto parent = model[target.group];
    Average support;
    support.add(parent.value, pull);
    int u = target.cell % side, v = target.cell / side;
    for (int j = std::max(0, v - radius); j <= std::min(side - 1, v + radius); ++j) {
        for (int i = std::max(0, u - radius); i <= std::min(side - 1, u + radius); ++i) {
            int id = field.lookup[j * side + i];
            if (id < 0) {
                continue;
            }
            const auto &c = field.cores[id];
            if (c.group != target.group || fold(c, block) == held) {
                continue;
            }
            double distance = ((i - u) * (i - u) + (j - v) * (j - v)) / double(radius * radius);
            if (distance >= 1.) {
                continue;
            }
            double w = (1. - distance) * (1. - distance) * confidence(c);
            const double feature[n] = {(c.summer.nir - target.summer.nir) * .0001,
                                       (c.early.nir - target.early.nir) * .00005,
                                       (c.mid.nir - target.mid.nir) * .00005,
                                       (c.early.growth() - target.early.growth()) * .25,
                                       (c.mid.growth() - target.mid.growth()) * .25};
            for (int a = 0; a < n; a++) {
                centre[a] += w * feature[a];
                product[a] += c.colour * (w * feature[a]);
                for (int b = 0; b < n; b++) {
                    gram[a][b] += w * feature[a] * feature[b];
                }
            }
            support.add(c.colour, w);
        }
    }
    // Remove the weighted mean and regularize each slope. The resulting
    // normal matrix is positive definite. Share its factorization over RGB.
    V3 mu = support.mean(), prediction = mu;
    for (int a = 0; a < n; a++) {
        product[a] = product[a] - mu * centre[a];
        for (int b = 0; b < n; b++) {
            gram[a][b] -= centre[a] * centre[b] / support.mass;
        }
        gram[a][a] += penalty * penalty * support.mass;
    }
    for (int a = 0; a < n; a++) {
        for (int b = a + 1; b < n; b++) {
            double coefficient = gram[b][a] / gram[a][a];
            for (int k = a + 1; k < n; ++k) {
                gram[b][k] -= gram[a][k] * coefficient;
            }
            product[b] = product[b] - product[a] * coefficient;
        }
    }
    for (int a = n - 1; a >= 0; a--) {
        for (int b = a + 1; b < n; b++) {
            product[a] = product[a] - product[b] * gram[a][b];
        }
        product[a] = product[a] / gram[a][a];
        prediction = prediction - product[a] * (centre[a] / support.mass);
    }
    return {parent.mass, prediction};
}

inline std::vector<Albedo> predict(const Fields &field, int held = -1, int block = 3) {
    const auto model = fit(field, held, false, block);
    std::vector<Albedo> ground(field.cores.size());
    for (size_t i = 0; i < ground.size(); ++i) {
        const auto &c = field.cores[i];
        if (c.group >= 0 && model[c.group].mass >= 2.) {
            ground[i] = guided(field, model, c, held, block);
        }
    }
    return ground;
}
} // namespace farm
