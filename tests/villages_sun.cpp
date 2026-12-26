#include "pass.hpp"
#include "space.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
constexpr unsigned n = 131072;

struct Probe {
    F4 point, dims, solar, stripe;
};

static_assert(sizeof(Probe) == 64);

bool hits(const Probe &a, bool deck = false) {
    // Independent ray intersection with six wall half-spaces, then both roof panels.
    auto m = a.dims;
    auto d = a.solar;
    auto p = a.point;
    double start = 0, stop = 1e8;
    auto half = [&](double slope, double capacity) {
        if (slope > 0) {
            stop = std::min(stop, capacity / slope);
        } else if (slope < 0) {
            start = std::max(start, capacity / slope);
        } else if (capacity < 0) {
            stop = -1;
        }
    };
    if (deck) {
        for (double s : {-1., 1.}) {
            half(-s * d.x, m.x - s * p.x);
            half(-s * d.y, m.y - s * p.y);
            half(s, m.z * .5 - s * p.z);
        }
        return start <= stop;
    }
    double peak = double(m.z) + m.w;
    for (double s : {-1., 1.}) {
        half(-s * d.x, m.x - .29 - s * p.x);
        half(-s * d.y, m.y - .29 - s * p.y);
        double slope = s * m.w / m.y;
        half(1. - slope * d.y, peak - p.z - slope * p.y);
    }
    if (start <= stop) {
        return true;
    }
    for (double s : {-1., 1.}) {
        double slope = s * m.w / m.y;
        double denominator = 1. - slope * d.y;
        if (std::abs(denominator) < 1e-14) {
            continue;
        }
        double t = (peak - p.z - slope * p.y) / denominator;
        double x = p.x - t * d.x, y = s * (p.y - t * d.y);
        if (t >= 0 && std::abs(x) <= m.x && y >= 0 && y <= m.y) {
            return true;
        }
    }
    return false;
}

double area(double x, double half, double width) {
    return std::max(0., std::min(x + width * .5, half) - std::max(x - width * .5, -half)) / width;
}

struct Gloss {
    double sum = 0, square = 0, flat = 0, filtered = 0, error = 0;

    void sample(const Probe &a, float result, bool sheet) {
        auto ray = [](double t, double z) {
            double r = std::sqrt(1. - z * z);
            return V3{std::cos(pi * t) * r, std::sin(pi * t) * r, z};
        };
        auto view = ray(a.point.w, a.solar.z), light = ray(a.stripe.w, a.solar.w);
        auto h = unit(view + light);
        double slope = sheet ? .23 : .26;
        double a2 = std::pow(sheet ? .42 : .625, 4);
        double f = .04 + .96 * std::pow(1. - dot(view, h), 5);
        auto ggx = [&](double k) {
            V3 normal = unit({k, 0., 1.});
            double nv = dot(normal, view), nl = dot(normal, light), nh = dot(normal, h);
            double den = 1. + (a2 - 1.) * nh * nh;
            double dist = a2 / (pi * den * den);
            double vis = .5 / (nl * std::sqrt(a2 + (1. - a2) * nv * nv) +
                               nv * std::sqrt(a2 + (1. - a2) * nl * nl));
            return f * dist * vis * nl * nv / (view.z * normal.z);
        };
        constexpr int phases = 96;
        double target = 0;
        for (int j = 0; j < phases; j++) {
            target += ggx(slope * std::sin((j + .5) * (2 * pi / phases)));
        }
        target /= phases;
        sum += target;
        square += target * target;
        flat += (target - ggx(0.)) * (target - ggx(0.));
        filtered += (target - f * result) * (target - f * result);
        error += f * result - target;
    }

    void check(const char *type) const {
        printf("%s reflection relative RMS, flat %.5f, filtered %.5f, mean bias %+.5f\n", type,
               std::sqrt(flat / square), std::sqrt(filtered / square), error / sum);
        if (!(filtered < flat * .05 && std::abs(error) < .04 * sum)) {
            throw std::runtime_error("Unstable roof reflection");
        }
    }
};

void probes(std::vector<Probe> &values) {
    uint32_t seed = 8267701;
    auto rand = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216.f);
    };
    for (unsigned i = 0; i < n; ++i) {
        F4 m{1.5f + 14 * rand(), 1.25f + 10 * rand(), .75f + 10 * rand(), 0};
        m.w = .063f + 1.23f * m.y * rand();
        float t = rand() * 6.2831853f;
        float slope = std::exp2(10 * rand() - 5);
        F4 sun{std::cos(t) * slope, std::sin(t) * slope, 0, 0};
        if (!(i & 7u)) {
            sun.x = 0;
        }
        if (!(i & 15u)) {
            sun.y = 0;
        }
        float z = i % 3u == 0 ? m.z + m.w * rand() : -4 + (8 + m.z) * rand();
        float offset = std::max(0.f, m.z + m.w - z) * rand();
        F4 p{sun.x * offset + m.x * (2.8f * rand() - 1.4f),
             sun.y * offset + m.y * (2.8f * rand() - 1.4f), z, 0};
        F4 stripe{511 * rand() - 255, .003f + .997f * rand(), std::exp2(15 * rand() - 10),
                  2 * rand() - 1};
        values[i] = {p, m, sun, stripe};
    }
    for (auto &sample : values) {
        sample.point.w = 2.f * rand() - 1.f;
        sample.solar.z = .26f + .74f * rand();
        sample.solar.w = .26f + .74f * rand();
    }
}
} // namespace

int main() try {
    std::vector<Probe> values(n);
    probes(values);
    Gpu gpu;
    gpu.open();
    Buffer in, out, optics;
    optics.create(gpu, sizeof(float) * 2 * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    in.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, values.data(), n * sizeof(Probe));
    out.create(gpu, sizeof(F4) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "villages_check.comp", {storage(in), storage(out), storage(optics)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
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
    auto result = static_cast<const F4 *>(out.ptr);
    unsigned total = 0, decks = 0, bad = 0;
    double worst = 0, peak = 0, rms = 0;
    for (unsigned i = 0; i < n; ++i) {
        auto r = result[i];
        if (!(std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.z) &&
              std::isfinite(r.w))) {
            throw std::runtime_error("Nonfinite projection");
        }
        bool hit = hits(values[i]);
        total += hit;
        if (hit != (r.x <= 0)) {
            ++bad;
            worst = std::max(worst, std::abs(double(r.x)));
        }
        bool deck = hits(values[i], true);
        decks += deck;
        if (deck != (r.w <= 0)) {
            ++bad;
            worst = std::max(worst, std::abs(double(r.w)));
        }
        auto l = values[i].stripe;
        double want = 0;
        for (int k = -18; k <= 18; k++) {
            want += area(double(l.x) - std::round(l.x) - k, .5 * l.y, std::max(.001, double(l.z)));
        }
        double error = std::max(std::abs(want - r.y), std::abs(area(l.w, l.y, l.z) - r.z));
        peak = std::max(peak, error);
        rms += error * error;
    }
    printf("%u shadow rays, %u houses and %u decks occluded, %u mismatches, largest gap %.7f m\n",
           n, total, decks, bad, worst);
    printf("%u filtered stripe and pane pairs, RMS %.7f max %.7f\n", n, std::sqrt(rms / n), peak);
    auto reflection = static_cast<const float *>(optics.ptr);
    Gloss faces[2];
    double transferError = 0.;
    for (unsigned i = 0; i < 32768; ++i) {
        if (!(std::isfinite(reflection[2 * i]) && std::isfinite(reflection[2 * i + 1]))) {
            throw std::runtime_error("Nonfinite roof reflection or ridge gain");
        }
        faces[i & 1].sample(values[i], reflection[2 * i], !(i & 1));
        double t = pi * values[i].stripe.w;
        double gain = t == 0 ? 1. : std::sin(t) / t;
        transferError = std::max(transferError, std::abs(gain - reflection[2 * i + 1]));
    }
    faces[0].check("Sheet");
    faces[1].check("Clay");
    printf("Ridge gain vs sinc max %.6f\n", transferError);
    if (worst > .0005 || peak > .0004 || transferError > .00135) {
        throw std::runtime_error("Village shader parity failure");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
