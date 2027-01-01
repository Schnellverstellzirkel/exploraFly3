#include "lanes.hpp"
#include "lanes_profiles.hpp"
#include "pass.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace fly;

namespace {
struct Stroke {
    double x, y, u, v, width;

    double clearance(double a, double b) const {
        double dx = u - x, dy = v - y;
        double t = std::clamp(((a - x) * dx + (b - y) * dy) / (dx * dx + dy * dy), 0., 1.);
        double q = a - x - t * dx, r = b - y - t * dy;
        return std::sqrt(q * q + r * r) - width * .5;
    }
};

struct Query {
    float a, b, d, r, x, y, region, value;
};

static_assert(sizeof(Query) == 32);

double area(double a, double b, double d, double r) {
    // Independent convex polygon clipping of a unit pixel by the two edges.
    struct Vertex {
        double x, y;
    };

    std::array<Vertex, 8> v{{{-.5, -.5}, {.5, -.5}, {.5, .5}, {-.5, .5}}};
    int n = 4;
    for (double sign : {1., -1.}) {
        auto side = [&](Vertex p) { return sign * (p.x * a + p.y * b - d) - r; };
        std::array<Vertex, 8> next{};
        int j = 0;
        for (int i = 0; i < n; ++i) {
            Vertex p = v[i], q = v[(i + 1) % n];
            double s = side(p), t = side(q);
            if (s <= 0) {
                next[j++] = p;
            }
            if ((t <= 0) != (s <= 0)) {
                double k = s / (s - t);
                next[j++] = {p.x + (q.x - p.x) * k, p.y + (q.y - p.y) * k};
            }
        }
        v = next;
        n = j;
    }
    double sum = 0.;
    for (int i = 0; i < n; i++) {
        auto p = v[i], q = v[(i + 1) % n];
        sum += p.x * q.y - p.y * q.x;
    }
    return .5 * sum;
}

void checkCrossings(std::span<const uint32_t> words) {
    // An entirely dry synthetic slope isolates the bridge trim from water.
    Terrain field;
    field.width = field.height = gridSide;
    field.values.resize(size_t(gridSide) * gridSide);
    field.regions.set(0, 0, Region::olden);
    for (size_t i = 0; i < field.values.size(); i++) {
        field.values[i] = uint16_t(2300 + i % gridSide);
    }
    auto packet = lanes::clipSubmerged(words, field);
    for (auto &deck : lanes::profile::crossings) {
        auto clearance = [&](double along, double lateral) {
            Point p = deck.centre + deck.axis * along + cross(zenith, deck.axis) * lateral;
            return lanes::clearance(packet, int(Region::olden), p.x + .5 * regionWidth,
                                    p.y + .5 * regionWidth);
        };
        for (int end : {-1, 1}) {
            double x = end * deck.metres * .5;
            // The approaches curve. Probe on the fitted road axis.
            double centre = deck.section(end, 8.).offset;
            if (clearance(x, 0.) > -.5 || clearance(x + end * 8., centre) > -1.5 ||
                clearance(x, .5 * deck.width) < .35 || clearance(x, -.5 * deck.width) < .35) {
                throw std::runtime_error("Bridge setback or pavement clearance");
            }
        }
    }
}

void malformed() {
    auto reject = [](const std::vector<uint32_t> &data) {
        try {
            lanes::validate(data);
        } catch (const std::runtime_error &) {
            return;
        }
        throw std::runtime_error("Malformed lane table accepted");
    };
    std::vector<uint32_t> words(lanes::roots);
    lanes::validate(words);
    words[0] = 65536;
    reject(words);
    words.resize(lanes::roots + 18);
    words[lanes::roots] = uint32_t(((lanes::roots + 16) / 2) << 8) | 1;
    reject(words);
    words[lanes::roots + 16] = 1u << 22;
    reject(words);
    words[lanes::roots + 17] = 1;
    lanes::validate(words);
    words[lanes::roots] += 1;
    reject(words);
    words[lanes::roots] = 0;
    reject(words);
    words[0] = 65537;
    reject(words);
}

std::vector<Stroke> load(const char *path, int region, size_t required = 10) {
    std::ifstream in(path);
    std::vector<Stroke> result;
    Stroke s;
    std::string kind;
    double x = region ? 5600. : -6810., y = region ? 3940. : -2880.;
    while (in >> s.x >> s.y >> s.u >> s.v >> s.width >> kind) {
        if (std::max(std::abs(s.x - x), std::abs(s.y - y)) < 800.) {
            result.push_back(s);
        }
    }
    if (!in.eof() || result.size() < required) {
        throw std::runtime_error("Missing lane test extract");
    }
    return result;
}
} // namespace

int main(int argc, char **argv) try {
    malformed();
    auto words = lanes::read(argc > 1 ? argv[1] : "assets/lanes.efl");
    if (argc == 1) {
        checkCrossings(words);
    }
    Gpu gpu;
    gpu.open();
    {
        Terrain alternate;
        alternate.surveyPath = "outside";
        alternate.width = alternate.height = gridSide;
        alternate.regions.set(0, 0, Region::fjord);
        Buffer empty;
        loadLanes(gpu, empty, alternate, "no-packaged-lanes");
        if (empty.size != lanes::roots * sizeof(uint32_t)) {
            throw std::runtime_error("Imported surveys need a full empty root table");
        }
    }
    Buffer table, probes;
    table.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, words.data(), words.size() * 4);
    constexpr int n = 65536;
    probes.create(gpu, sizeof(Query) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto values = static_cast<Query *>(probes.ptr);
    std::vector<double> expected(n), gap(n, 6.);
    std::array<std::vector<Stroke>, 2> truth;
    if (argc > 2) {
        truth[0] = load(".cache/lanes/fjord-metric.tsv", 0);
        truth[1] = load(".cache/lanes/olden-bridge.tsv", 1);
        if (std::string_view(argv[2]) != "--base") {
            auto branches = load(".cache/lanes/driveways.tsv", 1);
            truth[1].insert(truth[1].end(), branches.begin(), branches.end());
            if (std::string_view(argv[2]) != "--access") {
                auto gates = load(".cache/plots/gatepaths.tsv", 1, 2);
                truth[1].insert(truth[1].end(), gates.begin(), gates.end());
            }
        }
    }
    uint32_t seed = 0x5ba137u;
    auto random = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) * (1.f / 16777216.f);
    };
    for (int i = 0; i < n; ++i) {
        auto &q = values[i];
        q.a = std::exp2(random() * 10. - 8.);
        q.b = std::exp2(random() * 10. - 8.);
        q.r = i % 3 == 0 ? .05f : .01f + random() * 3.5f;
        q.d = (q.r + .5f * (q.a + q.b)) * (2 * random() - 1.f);
        if (i % 4 == 0) {
            q.d = q.r + (random() - .5f) * (q.a + q.b);
        }
        expected[i] = area(q.a, q.b, q.d, q.r);
        q.value = -100.;
        q.region = float((i % 5) + 2);
        q.x = random() * 40960.;
        q.y = random() * 40960.;
        int region = i & 1;
        if (!truth[region].empty() && i < 8192) {
            auto &segments = truth[region];
            auto &s = segments[unsigned(random() * segments.size())];
            double t = random();
            q.x = float(20480. + s.x + (s.u - s.x) * t + 12. * (random() - .5));
            q.y = float(20480. + s.y + (s.v - s.y) * t + 12. * (random() - .5));
            double x = region ? 5600. : -6810., y = region ? 3940. : -2880.;
            if (std::max(std::abs(q.x - 20480. - x), std::abs(q.y - 20480. - y)) > 700.) {
                continue;
            }
            q.region = float(region);
            for (auto &a : segments) {
                gap[i] = std::min(gap[i], a.clearance(q.x - 20480., q.y - 20480.));
            }
        }
    }
    // A public route and an alpine path, plus atlas and invalid borders.
    auto witness = [&](int i, float x, float y, float region, double expectedGap) {
        values[i].x = x;
        values[i].y = y;
        values[i].region = region;
        gap[i] = expectedGap;
    };
    witness(n - 1, 20480 + 5490.f, 20480 + 3695.f, 1, 0.);
    witness(n - 2, -.01, 25000.f, 1, 6.);
    witness(n - 3, 40960., 20480., 0, 6.);
    witness(n - 4, 10., -7., 0, 6.);
    witness(n - 5, 20480 - 5149.97f, 20480 - 1398.22f, 0, 0.);
    Pass check;
    check.compute(gpu, "lanes-check.comp", {storage(table), storage(probes)});
    auto cmd = gpu.begin();
    check.bind(cmd, 0);
    vkCmdDispatch(cmd, n / 64, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    double rms = 0., maximum = 0., gap2 = 0., worstGap = 0., worstCPU = 0.;
    unsigned locations = 0;
    for (int i = 0; i < n; ++i) {
        const auto &v = values[i];
        if (!(v.r >= 0 && v.r <= 1 && std::isfinite(v.value))) {
            throw std::runtime_error("Non-finite lane evaluation");
        }
        double e = std::abs(v.r - expected[i]);
        rms += e * e;
        maximum = std::max(e, maximum);
        auto cpu = lanes::clearance(words, int(v.region), v.x, v.y);
        worstCPU = std::max(worstCPU, std::abs(cpu - v.value));
        if (i == n - 1 || i == n - 5) {
            if (v.value >= 0.) {
                throw std::runtime_error("Reference lane absent");
            }
            continue;
        }
        if (v.region > 1 && v.value != 6.) {
            throw std::runtime_error("Lane in a different region");
        }
        if (v.region <= 1) {
            ++locations;
            e = std::abs(v.value - gap[i]);
            if (e > .2 && e > worstGap) {
                std::printf("Check region %.0f at %.3f %.3f: %.3f v %.3f\n", v.region, v.x - 20480,
                            v.y - 20480, v.value, gap[i]);
            }
            gap2 += e * e;
            worstGap = std::max(e, worstGap);
        }
    }
    std::printf(
        "%d filtered strips vs clipped area RMS %.8f max %.8f, %u clearances RMS %.4f max %.4f m\n",
        n, std::sqrt(rms / n), maximum, locations, std::sqrt(gap2 / locations), worstGap);
    std::printf("CPU and GPU signed clearance worst disagreement %.8f m\n", worstCPU);
    return maximum < .0002 && worstGap < .20 && worstCPU < .00002 ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
