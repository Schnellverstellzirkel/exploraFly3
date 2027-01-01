// Restore climate and terrain agreement after tools/coast.cpp changes a
// coastline. Offline only. See coastfit.md for sources, fit and validation.
#include "../../tools/cover.hpp"
#include <fstream>

namespace {
using source::N;
constexpr int area = N * N;
using source::smooth;
using std::lerp;

struct Cover {
    int snow, green, trees, light;

    explicit Cover(uint16_t word)
        : snow((word >> 8) & 15), green((word >> 4) & 15), trees(word >> 12), light(word & 15) {}

    uint16_t pack() const {
        return uint16_t(trees << 12 | snow << 8 | green << 4 | light);
    }
};

// Empirical conditional distributions. Interpolate between elevation and
// slope bands. The third index can also be the result of a previous step.
using Cdf = std::array<float, 16>;

struct Table {
    static constexpr int heights = 24, slopes = 7, states = 16;
    static constexpr int row = slopes * states;
    static constexpr int size = heights * row;
    std::vector<Cdf> bins = std::vector<Cdf>(size);

    void record(float z, float slope, int state, int value) {
        bins[int(z + .5f) * row + int(slope + .5f) * states + state][value]++;
    }

    // Count nearby bins more often as the search box expands.
    // Cap each neighbour at eight effective observations per scale.
    static void pool(Cdf &sum, const std::vector<Cdf> &raw, int i, int radius) {
        int h = i / row, a = i / states % slopes, s = i % states;
        for (int k = std::max(0, h - radius); k <= std::min(heights - 1, h + radius); ++k) {
            for (int j = std::max(0, a - radius); j <= std::min(slopes - 1, a + radius); ++j) {
                for (int t = std::max(0, s - radius); t <= std::min(states - 1, s + radius); ++t) {
                    const auto &b = raw[k * row + j * states + t];
                    float weight = std::min(1.f, 8.f / std::max(1.f, b.back()));
                    for (int u = 0; u < 16; u++) {
                        sum[u] += weight * b[u];
                    }
                }
            }
        }
    }

    void fit() {
        auto raw = bins;
        for (auto &b : raw) {
            for (int k = 1; k < 16; k++) {
                b[k] += b[k - 1];
            }
        }
        for (int i = 0; i < size; i++) {
            Cdf sum = raw[i];
            for (int radius = 1; radius <= heights && sum.back() < 64; radius *= 2) {
                pool(sum, raw, i, radius);
            }
            if (sum.back() == 0) {
                throw std::runtime_error("No analogue samples");
            }
            for (int k = 0; k < 16; k++) {
                bins[i][k] = sum[k] / sum.back();
            }
        }
    }

    Cdf get(float z, float slope, int state) const {
        int bottom = std::min(int(z), heights - 2);
        int start = std::min(int(slope), slopes - 2);
        auto b = bins.data() + bottom * row + start * states + state;
        auto at = [&](int i, int k) {
            return b[i][k] + (slope - start) * (b[i + states][k] - b[i][k]);
        };
        Cdf result;
        for (int k = 0; k < 16; k++) {
            float low = at(0, k);
            result[k] = low + (z - bottom) * (at(row, k) - low);
        }
        return result;
    }
};

// A quantised observation occupies an interval of probability mass.
// Fade its rank into an independent field as the habitat changes.
// Ordinarily a mixture of two uniforms loses both tails. Evaluate the
// mixture CDF to recover uniform ranks, conditioning on snow presence
// for melt so that no bare pixel ever receives new snow.
float rank(const Cdf &cdf, int value, float tie, float reset, int first = 0) {
    float base = first ? cdf[first - 1] : 0.f;
    float low = value ? cdf[value - 1] : 0.f;
    float prior = lerp(low, cdf[value], tie);
    if (reset == 0) {
        return prior;
    }
    if (reset == 1) {
        return lerp(base, 1.f, tie);
    }
    float r = lerp(prior, lerp(base, 1.f, tie), reset);
    float left = base, result = base;
    for (int i = first; i < 16; ++i) {
        float right = cdf[i];
        if (right > left) {
            float a = lerp(left, base, reset);
            float b = lerp(right, 1.f, reset);
            float fraction = b > a ? source::clamp((r - a) / (b - a)) : float(r >= b);
            result += (right - left) * fraction;
            left = right;
        }
    }
    return result;
}

int quantile(const Cdf &cdf, float q) {
    int v = 0;
    q = std::clamp(q, .0001f, .9999f);
    while (v < 15 && cdf[v] < q) {
        v++;
    }
    return v;
}

struct Surface {
    float z, slope, north;
    Surface(const float *p) {
        z = (p[0] + p[1] + p[N] + p[N + 1]) * .25f;
        float dx = (p[1] + p[N + 1] - p[0] - p[N]) * .05f;
        float dy = (p[N] + p[N + 1] - p[0] - p[1]) * .05f;
        float d = dx * dx + dy * dy;
        slope = std::atan(std::sqrt(d)) * 3.819718634f; // 15 degrees per bin
        north = -dy / std::sqrt(1.f + d);
    }

    float height() const {
        return std::clamp(z / 80.f - .5f, 0.f, 23.f);
    }

    int exposure() const {
        return int(8.f + 5.f * north);
    }
};

// A smooth random rank inside quantisation ties. The old snow map often
// saturates for hundreds of metres over the interior of a glacier.
float lattice(int i, int j, unsigned seed) {
    uint32_t v = uint32_t(i) * 0x9e3779b9u + uint32_t(j) * 0x85ebca77u + seed;
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    int n = int((v & 255) + ((v >> 8) & 255) + ((v >> 16) & 255) + (v >> 24));
    return (n - 510) * .006766f;
}

float noise(float x, float y, unsigned seed) {
    int i = int(x), j = int(y);
    float u = x - i, v = y - j;
    auto row = [&](int r) { return (1.f - u) * lattice(i, r, seed) + u * lattice(i + 1, r, seed); };
    float variance = (1.f - 2.f * u * (1.f - u)) * (1.f - 2.f * v * (1.f - v));
    return ((1.f - v) * row(j) + v * row(j + 1)) / std::sqrt(variance);
}

float field(int x, int y, unsigned seed) {
    return .095f * lattice(x, y, seed) + .48f * noise(x * .30f, y * .30f, seed + 1) +
           .49f * noise((.6f * x + .8f * y) * .115f, (4096 + .8f * x - .6f * y) * .115f, seed + 2) +
           .53f * noise((.8f * x + .6f * y) * .042f, (4096 + .6f * x - .8f * y) * .042f, seed + 3) +
           .455f * noise(x * .014f, y * .014f, seed + 4);
}

float phi(float z) {
    return .5f * std::erfc(-.70710678f * z);
}

// Two-sided exponential filters. A momentary snow patch should not
// block a stand, nor should one inland pool create an oceanic climate.
void spread(std::vector<float> &v, float a) {
    auto pass = [&](int start, int step, int count) {
        for (int i = start; i != start + step * count; i += step) {
            v[i] += a * (v[i - step] - v[i]);
        }
    };
    for (int y = 0; y < area; y += N) {
        pass(y + 1, 1, N - 1);
        pass(y + N - 2, -1, N - 1);
    }
    for (int y = N; y < area; y += N) {
        for (int x = 0; x < N; x++) {
            v[y + x] += a * (v[y + x - N] - v[y + x]);
        }
    }
    for (int y = area - 2 * N; y >= 0; y -= N) {
        for (int x = 0; x < N; x++) {
            v[y + x] += a * (v[y + x + N] - v[y + x]);
        }
    }
}

struct Exposure {
    std::vector<float> shore, ice;
    Exposure(const std::vector<float> &terrain, const std::vector<uint16_t> &cells)
        : shore(area), ice(area) {
        for (int i = 0; i < area; ++i) {
            Cover v(cells[i]);
            shore[i] = terrain[i] < 0;
            ice[i] = v.light >= 11 && v.green <= 2 && v.snow >= 10;
        }
        spread(shore, .965f);
        spread(ice, .93f);
    }

    float penalty(int i, Surface s) const {
        float open = source::clamp(2.f * shore[i]) * smooth(320.f, 40.f, s.z);
        float bare = ice[i] * smooth(3.f, .7f, s.slope);
        return (.85f * open + .48f * bare) * smooth(780.f, 470.f, s.z);
    }
};

struct Habitat {
    Table snow, green, trees, light;

    void train(Surface s, Cover v) {
        float h = s.height();
        snow.record(h, s.slope, s.exposure(), v.snow);
        green.record(h, s.slope, v.snow, v.green);
        trees.record(h, s.slope, v.green, v.trees);
        light.record(h, std::max(v.trees, v.snow) * .4f, v.green, v.light);
    }

    void fit() {
        snow.fit();
        green.fit();
        trees.fit();
        light.fit();
    }

    Cover transfer(const float *p, Surface a, Surface b, Cover v, int x, int y, unsigned seed,
                   float penalty) {
        float drop = a.z - b.z;
        float source = a.height(), target = b.height();
        float climate = smooth(20.f, 180.f, drop);
        float reset = smooth(100.f, 750.f, drop);

        // Dark, level water samples in the source can turn into exposed
        // slopes after the coast warp. Their ranks carry no land signal.
        if (a.slope < .08f && v.green <= 2 && v.light < 5 && b.slope > .08f) {
            reset = 1.f;
        }

        // Convex ribs lose substrate. A sheltered hollow tends to hold
        // drifted snow and can revegetate after it thaws.
        auto ridge = [&](int r) {
            auto sum = [&](int i) { return p[i] + p[i + 1] + p[i + N] + p[i + N + 1]; };
            float mean = (sum(r) + sum(-r) + sum(r * N) + sum(-r * N)) * .0625f;
            return std::clamp((b.z - mean) / (1.f + r), -2.f, 2.f);
        };
        float relief = .5f * ridge(2) + .32f * ridge(8) + .18f * ridge(24);
        auto blend = [&](int before, int after) {
            return int(lerp(float(before), float(after), climate) + .5f);
        };
        Cover out = v;
        if (v.snow) {
            float tie = phi(field(x, y, seed) - .55f * relief);
            float q = rank(snow.get(source, a.slope, a.exposure()), v.snow, tie, reset, 1);
            // Isolated bright returns and avalanche debris in valleys
            // are poor evidence for new snow on a distant low shore.
            // Trim only the extreme upper tail after large transfers.
            float support = .998f - .018f * reset * smooth(760.f, 320.f, b.z);
            int after = quantile(snow.get(target, b.slope, b.exposure()), std::min(q, support));
            out.snow = blend(v.snow, std::min(v.snow, after));
        }
        float plants = field(x, y, seed + 11);
        float g = rank(green.get(source, a.slope, v.snow), v.green,
                       phi(.94f * plants - .30f * relief), reset);
        // The lowest tail on flat valley floors includes roads, roofs
        // and working ground. Those spectra have little support on an
        // unbroken lowland slope. Retain them on the strand, broken rock
        // and steep ribs, and where the original survey still dominates.
        float soil = smooth(620.f, 270.f, b.z) * smooth(2.f, 16.f, b.z) *
                     smooth(2.4f, .8f, b.slope) * smooth(1.6f, .6f, std::abs(relief));
        g += .045f * reset * soil * smooth(.15f, 0.f, g);
        out.green = blend(v.green, quantile(green.get(target, b.slope, out.snow), g));

        // The source canopy regressor already sees the lowered terrain.
        // Transfer its residual conditional on the old spectral evidence.
        float stand = field(x, y, seed + 23);
        float c = rank(trees.get(target, b.slope, v.green), v.trees,
                       phi(.96f * stand - .35f * relief), reset);
        // Reduce the odds of a dense stand on unprotected marine
        // margins and extensive smooth late-snow beds.
        c /= c + (1.f - c) * std::exp(penalty);
        float canopy = quantile(trees.get(target, b.slope, out.green), c);
        canopy *= smooth(0.f, 5.f, b.z) * smooth(4.5f, 2.8f, b.slope);
        out.trees = blend(v.trees, int(canopy + .5f));
        if (b.z <= 0.f || b.z >= 1100.f || out.green < 2) {
            out.trees = 0;
        }

        float l = rank(light.get(source, std::max(v.trees, v.snow) * .4f, v.green), v.light,
                       phi(field(x, y, seed + 41) - .10f * stand), reset);
        out.light =
            blend(v.light,
                  quantile(light.get(target, std::max(out.trees, out.snow) * .4f, out.green), l));
        return out;
    }
};

bool outerBelt(int x, int y) {
    // At least one corner is in the domain of tools/coast.cpp::mainland.
    double dx = std::abs(10. * x - 20475.) + 5.;
    double dy = std::abs(10. * y - 20475.) + 5.;
    return dx * dx * dx * dx + dy * dy * dy * dy > std::pow(20480. - 9800., 4);
}

void transfer(const char *heights, const char *survey, const char *out, float datum,
              unsigned seed) {
    auto h = fly::loadHeights(heights);
    std::vector<float> from(area), to(area);
    std::ifstream input(survey, std::ios::binary);
    if (!input.read(reinterpret_cast<char *>(from.data()), area * 4) || input.peek() != EOF) {
        throw std::runtime_error("Invalid pre-coast grid");
    }
    std::vector<uint16_t> result(area);
    if (std::fread(result.data(), sizeof(uint16_t), area, stdin) != area ||
        std::fgetc(stdin) != EOF || std::ferror(stdin)) {
        throw std::runtime_error("Invalid cover grid");
    }
    for (int i = 0; i < area; i++) {
        if (!std::isfinite(from[i]) || from[i] < -500.f || from[i] > 5000.f) {
            throw std::runtime_error("Invalid pre-coast height");
        }
        from[i] -= datum;
        to[i] = float(fly::altitude(h[i]));
    }
    Habitat model;
    int count = 0, changed = 0, eligible = 0;
    // Hold out one in seven 800 m blocks for the distribution checks.
    for (int y = 0; y < N - 1; y++) {
        for (int x = 0; x < N - 1; x++) {
            int i = y * N + x;
            if (!result[i] || (x / 80 + 3 * (y / 80)) % 7 == 0) {
                continue;
            }
            Surface a(&from[i]), b(&to[i]);
            if (b.z > 4.f && std::abs(a.z - b.z) < .1f && b.slope > .08f) {
                model.train(b, Cover(result[i]));
                count++;
            }
        }
    }
    model.fit();
    Exposure exposure(to, result);
    for (int y = 24; y < N - 25; y++) {
        for (int x = 24; x < N - 25; x++) {
            int i = y * N + x;
            if (std::max({to[i], to[i + 1], to[i + N], to[i + N + 1]}) < 0.f || !outerBelt(x, y)) {
                continue;
            }
            Surface a(&from[i]), b(&to[i]);
            if (a.z - b.z <= 20.f || (b.slope < .08f && a.slope < .08f && !result[i])) {
                continue;
            }
            uint16_t value =
                model.transfer(&to[i], a, b, Cover(result[i]), x, y, seed, exposure.penalty(i, b))
                    .pack();
            eligible++;
            changed += value != result[i];
            result[i] = value;
        }
    }
    printf("%d donors, %d of %d transferred cells changed\n", count, changed, eligible);
    source::writeCover(out, result);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 5 || (std::string(argv[1]) != "olden" && std::string(argv[1]) != "fjord")) {
        throw std::invalid_argument(
            "Usage: coastfit olden|fjord island.efh survey.f32 out.veg < cover.u16");
    }
    bool olden = std::string(argv[1]) == "olden";
    transfer(argv[2], argv[3], argv[4], olden ? 34.05f : 2.5f, olden ? 99173u : 30437u);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
