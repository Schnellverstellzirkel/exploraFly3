#include "clouds.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <random>

namespace {
using namespace fly;
constexpr double g = .862;

V3 sample(const CloudSource &source, double near, double far, double cosine) {
    auto u = [](double t) { return t < .0625 ? 16. * t : 17. + 4. * std::log2(t); };
    constexpr int n = CloudSource::lengths;
    constexpr int m = CloudSource::angles;
    double x = std::min(n - 1., u(near)), y = std::min(n - 1., u(far)),
           v = std::sqrt(.5 - .5 * cosine), z = 2. * v / (1. + v) * (m - 1);
    int i = std::min(n - 2, int(x)), j = std::min(n - 2, int(y)), k = std::min(m - 2, int(z));
    auto fetch = [&](int a, int b, int c) {
        auto q = source.pixels[(c * n + b) * n + a];
        return V3{double(std::bit_cast<_Float16>(q[0])), double(std::bit_cast<_Float16>(q[1])), 0};
    };
    auto mix = [](V3 a, V3 b, double t) { return a + (b - a) * t; };
    auto row = [&](int b, int c) { return mix(fetch(i, b, c), fetch(i + 1, b, c), x - i); };
    auto plane = [&](int c) { return mix(row(j, c), row(j + 1, c), y - j); };
    return mix(plane(k), plane(k + 1), z - k);
}

double phase(double c) {
    double q = 1. + g * g - 2. * g * c;
    return (1. - g * g) / (4. * pi * q * std::sqrt(q));
}

double boundary(const CloudSource &source, double tau, bool forward) {
    // Integrate outgoing radiance over a hemisphere using the same volume
    // equation as a ray marcher, evaluated in units of mean free path.
    double flux = 0.;
    constexpr int directions = 64, steps = 128;
    for (int i = 0; i < directions; i++) {
        double v = (i + .5) / directions;
        double mu = 1. - v * v;
        double h = std::min(16., tau / mu) / steps;
        double radiance = 0.;
        for (int j = 0; j < steps; j++) {
            double path = (j + .5) * h;
            double near = forward ? tau - path * mu : path * mu;
            auto value = sample(source, near, tau - near, forward ? mu : -mu);
            radiance += value.x * std::exp(-path) * h;
        }
        flux += radiance * mu * 2. * v / directions;
    }
    return flux * 2. * pi + (forward ? std::exp(-tau) : 0.);
}

void scatter(const CloudSource &source, int paths) {
    std::mt19937 rnd(94203);
    auto draw = [&]() { return (rnd() + .5) / 4294967296.; };
    int cases = 0;
    double errors[3]{}, peaks[3]{}, variance[2]{};
    // Trace backwards from one collision. At every further collision
    // connect the source to the normal beam. A path reaching the upper
    // boundary also measures the response to an isotropic upper sky.
    V3 scenarios[] = {{.005, .02}, {.03, 1.}, {.125, 8.}, {.5, .5},  {1., 2.},
                      {2., 1.},    {3., .1},  {2., 6.},   {4., 4.},  {5., 11.},
                      {9., 7.},    {16., .2}, {.1, 24.},  {11., 17.}};
    for (auto layers : scenarios) {
        double front = layers.x, total = front + layers.y;
        for (double mu : {-1., -.79, -.4, -.01, .2, .6, .87, .96, .99, 1.}) {
            double b = 0., ss = 0., sky = 0.;
            auto value = sample(source, front, layers.y, mu);
            for (int p = 0; p < paths; p++) {
                double d = front, c = mu, beam = 0.;
                for (;;) {
                    beam += phase(c) * std::exp(-d);
                    double q = (1. - g * g) / (1. - g + 2. * g * draw());
                    double h = (1. + g * g - q * q) / (2. * g);
                    double s = std::sqrt(std::max(0., (1. - c * c) * (1. - h * h)));
                    c = std::clamp(c * h + s * std::cos(2. * pi * draw()), -1., 1.);
                    d += c * std::log(draw());
                    if (d < 0. || d > total) {
                        sky += d < 0.;
                        break;
                    }
                }
                b += beam;
                ss += beam * beam;
            }
            b /= paths;
            sky /= paths;
            double beamSE = std::sqrt(std::max(0., ss / paths - b * b) / paths);
            double skySE = std::sqrt(sky * (1. - sky) / paths);
            double single = phase(mu) * std::exp(-front);
            double gap[] = {std::abs(value.x - b), std::abs(value.y - sky), std::abs(single - b)};
            for (int i = 0; i < 3; i++) {
                errors[i] += gap[i];
                peaks[i] = std::max(peaks[i], gap[i]);
            }
            variance[0] += beamSE;
            variance[1] += skySE;
            cases++;
            if (gap[0] > std::max(.01, 5. * beamSE) || gap[1] > std::max(.015, 5. * skySE)) {
                printf("difference tau=(%.3f %.3f) mu=%+.2f beam %.5f vs %.5f ± %.5f, sky %.5f vs "
                       "%.5f ± %.5f\n",
                       front, total - front, mu, value.x, b, beamSE, value.y, sky, skySE);
            }
        }
    }
    printf("%d × %d paths · MAE beam %.5f (peak %.5f, mean SE %.5f) vs single %.5f (peak %.5f), "
           "sky %.5f (peak %.5f, mean SE %.5f)\n",
           cases, paths, errors[0] / cases, peaks[0], variance[0] / cases, errors[2] / cases,
           peaks[2], errors[1] / cases, peaks[1], variance[1] / cases);
}

bool checkGPU(const CloudSource &source) {
    constexpr int n = 32768;
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    Buffer samples;
    samples.create(gpu, n * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto values = static_cast<F4 *>(samples.ptr);
    auto probe = [](int i) {
        double v = (i + .5) / n;
        auto length = [&](double k) { return std::exp2(12. * std::fmod(k * v, 1.) - 6.); };
        double x = std::fmod(317. * v, 1.);
        return F4{float(length(83.)), float(length(29.)), float(1. - 2. * x * x), 0.f};
    };
    for (int i = 0; i < n; ++i) {
        values[i] = probe(i);
    }
    Pass test;
    test.compute(gpu, "cloudsource.comp", {storage(samples), texture(c.source, gpu.linear)});
    auto cmd = gpu.begin();
    test.bind(cmd, 0);
    vkCmdDispatch(cmd, n / 128, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    double peak[2]{}, errors[2]{};
    for (int i = 0; i < n; ++i) {
        auto q = probe(i);
        auto exact = sample(source, q.x, q.y, q.z);
        double e[] = {std::abs(values[i].x - exact.x), std::abs(values[i].y - exact.y)};
        for (int k = 0; k < 2; k++) {
            if (!std::isfinite(e[k])) {
                return false;
            }
            errors[k] += e[k];
            peak[k] = std::max(peak[k], e[k]);
        }
    }
    printf("Source GPU MAE beam %.6f peak %.5f, sky %.6f peak %.5f\n", errors[0] / n, peak[0],
           errors[1] / n, peak[1]);
    return peak[0] < .02 && peak[1] < .005;
}
} // namespace

int main(int argc, char **argv) {
    fly::CloudSource source;
    fly::CloudSlab slab;
    auto now = std::chrono::steady_clock::now();
    slab.build(&source);
    double time =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count();
    double drift = 0., closure = 0., highest = 0.;
    for (auto pair : source.pixels) {
        double b = double(std::bit_cast<_Float16>(pair[0])),
               s = double(std::bit_cast<_Float16>(pair[1]));
        if (!(b >= 0. && b <= 32. && s >= 0. && s <= 1.)) {
            return 1;
        }
        highest = std::max(b, highest);
    }
    for (double tau : {.01, .1, .25, .5, 1., 2., 4., 8., 16., 32., 64.}) {
        double t = boundary(source, tau, true), r = boundary(source, tau, false);
        double exact = slab.sample(1., (std::log2(tau) + 12.) / 18.).x;
        printf("depth %5.2f · R %.5f T %.5f (slab %.5f) · sum %.5f\n", tau, r, t, exact, r + t);
        drift = std::max(drift, std::max(std::abs(t - exact), std::abs(r + t - 1.)));
        for (int i = 0; i < 16; ++i) {
            double h = (i + .5) * tau / 16.;
            for (int j = 0; j < 80; j++) {
                double c = 2. * (j + .5) / 80. - 1.;
                double sum = sample(source, h, tau - h, c).y + sample(source, tau - h, h, -c).y;
                closure = std::max(closure, std::abs(sum - 1.));
            }
        }
    }
    printf("Source %.3f ms · %zu bytes · peak %.4f, flux drift %.5g sky residual %.5g\n", time,
           sizeof(source), highest, drift, closure);
    if (argc > 1) {
        scatter(source, std::clamp(std::atoi(argv[1]), 1, 4194304));
    }
    return drift > .006 || closure > .01 || (argc == 1 && !checkGPU(source));
}
