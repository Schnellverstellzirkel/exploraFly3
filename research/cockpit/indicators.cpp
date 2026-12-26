#include "pass.hpp"
#include "space.hpp"
#include "area.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace fly;

namespace {
struct Input {
    F4 panel, auxiliary, strip;
};

struct Result {
    F4 panel, auxiliary;
};

struct Stats {
    double sum = 0., max = 0.;

    void add(double d) {
        if (!std::isfinite(d)) {
            throw std::runtime_error("nonfinite reading");
        }
        max = std::max(max, std::abs(d));
        sum += d * d;
    }
};

using Scale = std::vector<std::pair<double, double>>;
using Index = std::map<std::string, Scale>;

Index read() {
    std::ifstream f("research/cockpitmatch/scales.csv");
    std::string line;
    std::getline(f, line);
    Index marks;
    while (std::getline(f, line)) {
        std::replace(line.begin(), line.end(), ',', ' ');
        std::istringstream row(line);
        std::string name, region;
        double x, y;
        if (!(row >> name >> x >> y >> region)) {
            throw std::runtime_error("invalid reference scale");
        }
        marks[name == "turnSlip" ? region : name].emplace_back(x, y);
    }
    marks.at("airspeed").insert(marks.at("airspeed").begin(), {0., 180.});
    marks.at("mach").insert(marks.at("mach").begin(), {.25, -180.});
    marks.at("radioHeight").emplace_back(450., 131.);
    return marks;
}

double expect(const Scale &marks, double x) {
    if (x <= marks.front().first) {
        return marks.front().second;
    }
    for (size_t i = 1; i < marks.size(); ++i) {
        auto [xa, ya] = marks[i - 1];
        auto [xb, yb] = marks[i];
        if (x <= xb) {
            return std::lerp(ya, yb, (x - xa) / (xb - xa));
        }
    }
    return marks.back().second;
}

void hostRead(VkCommandBuffer cmd) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}
} // namespace

int main() try {
    constexpr size_t n = 1 << 18;
    constexpr const char *names[] = {"airspeed", "mach", "radioHeight",    "variometer",
                                     "slip",     "turn", "oilTemperature", "coverage"};
    auto table = read();
    std::array<Scale, 7> marks;
    for (int k = 0; k < 7; ++k) {
        marks[k] = table.at(names[k]);
    }
    Gpu gpu;
    gpu.open();
    Buffer input, output;
    input.create(gpu, sizeof(Input) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    output.create(gpu, sizeof(Result) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto *src = static_cast<Input *>(input.ptr);
    auto *dst = static_cast<Result *>(output.ptr);
    Pass shader;
    shader.compute(gpu, "indicators.comp", {storage(input), storage(output)}, 0);
    std::mt19937 rnd(0x71a1b4);
    auto uniform = [&]() { return float(rnd() >> 8) * 0x1p-24f; };
    for (size_t i = 0; i < n; ++i) {
        auto x = [&](int k, float a, float b) {
            return i < marks[k].size() ? float(marks[k][i].first) : std::lerp(a, b, uniform());
        };
        float height = i < marks[2].size() ? .3048f * float(marks[2][i].first)
                                           : std::lerp(-8.f, i % 2 ? 121.92f : 1500.f, uniform());
        if (i == 21) {
            height = 121.92f;
        }
        if (i == 22) {
            height = std::nextafter(121.92f, 1000.f);
        }
        float angle = uniform() * 6.283185f;
        float radius = .015625f * std::exp2(7.f * uniform());
        float d = (2.f * uniform() - 1.f) * (1.f + radius);
        float a = std::cos(angle), b = std::sin(angle) * (.1f + .9f * uniform());
        if (i % 257 == 0) {
            a = 1.f;
            b = 0.f;
        }
        if (i % 509 == 0) {
            a = 0.f;
            b = 1.f;
        }
        src[i] = {{x(0, -12, 790), x(1, 0, 1.3f), height, x(3, -6000, 6000)},
                  {x(4, -25, 25), x(5, -8, 8), x(6, -60, 140), 0},
                  {a, b, d, radius}};
    }
    auto cmd = gpu.begin();
    shader.bind(cmd, 0, nullptr);
    vkCmdDispatch(cmd, n / 128, 1, 1);
    hostRead(cmd);
    gpu.finish(cmd);
    Stats stats[8];
    for (size_t i = 0; i < n; ++i) {
        auto p = src[i].panel, a = src[i].auxiliary, s = src[i].strip;
        double y[] = {p.x, p.y, p.z / (p.z > 121.92f ? 3.048 : .3048), p.w, a.x, a.y, a.z};
        auto q = dst[i].panel, b = dst[i].auxiliary;
        double z[] = {q.x, q.y, q.z, q.w, b.x, b.y, b.z};
        for (int k = 0; k < 7; ++k) {
            double correct = k == 2 && p.z < 0. ? -146. : expect(marks[k], y[k]);
            stats[k].add(z[k] - correct);
        }
        stats[7].add(b.w - reference(s.x, s.y, s.z, s.w));
    }
    puts("series,n,rms,max");
    bool valid = true;
    for (int k = 0; k < 8; ++k) {
        auto &s = stats[k];
        printf("%s,%zu,%.9g,%.9g\n", names[k], n, std::sqrt(s.sum / n), s.max);
        valid &= s.max < (k == 7 ? 1.e-5 : 5.e-4);
    }
    return valid ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
