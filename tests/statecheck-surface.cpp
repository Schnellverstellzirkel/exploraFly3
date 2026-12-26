// Direct measurements of the production wave shaders. Default 32² Vulkan
// smoke test is small enough for llvmpipe with validation layers enabled.
#include "frames.hpp"
#include "scene.hpp"
#include "wavebalance.hpp"
#include "wind.modes.hpp"
#include <cstdio>
#include <cstring>
#include <random>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
using namespace fly::water;
using Batch = std::vector<F4>;
constexpr double epoch = 7.134;
constexpr Point origin{112369.3765, -95789.2345, 12.};

struct Site {
    const char *name;
    double wind;
    F4 location;
};

constexpr F4 ocean{512, .35f, 1, 1};
constexpr Site deep{"deep", 4.8, ocean};
const Site sites[]{
    {"zero", 0, ocean},
    {"lake", 4.8, {24, .2f, .32f, float(std::sqrt(300. / 18000.))}},
    {"inlet", 4.8, {92, .12f, .62f, float(std::sqrt(1210. / 18000.))}},
    {"channel", 4.8, {42, .09f, .76f, float(std::sqrt(140. / 18000.))}},
    {"strait", 4.8, {110, .17f, .85f, float(std::sqrt(3030. / 18000.))}},
    deep,
    {"rough", 7., ocean},
};

void check(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

struct Probe {
    struct Push {
        F4 site;
        uint32_t mode, count;
    };

    Gpu gpu;
    Spectrum basis;
    Waves waves;
    Filters filters;
    Buffer uniforms, points, results;
    Image lut;
    Pass pass;
    Frame frame;
    Uniforms scene{};
    double waveMs{}, surfaceMs{};

    explicit Probe(size_t count) {
        gpu.open();
        basis.build({});
        waves.create(gpu, basis);
        filters.create(gpu, waves.surface);
        uniforms.create(gpu, sceneStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                        true);
        points.create(gpu, count * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        results.create(gpu, count * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        WaveBalance gains;
        gains.build();
        constexpr int width = WaveBalance::width, height = 96 + WaveBalance::rows;
        std::array<_Float16, width * height * 4> data{};
        std::copy(gains.gains.begin(), gains.gains.end(), data.begin() + 96 * width * 4);
        lut.upload(gpu, {width, height}, VK_FORMAT_R16G16B16A16_SFLOAT, data.data(), sizeof data);
        auto optical = texture(lut, gpu.linear);
        pass.compute(gpu, "statecheck-surface.comp",
                     {uniform(uniforms, sceneStride), texture(filters.map, gpu.repeat),
                      storage(points), storage(results), slot(22, optical), slot(24, optical)},
                     sizeof(Push));
        frame.create(gpu, 0);
        for (int i = 0; i < bands; i++) {
            double t = rotation[i];
            scene.waves[i] =
                pack({std::cos(t), std::sin(t), 1. / lengthScale[i]}, basis.energy[i].slope2);
        }
    }

    Batch sample(const Batch &input, Site site = deep, double seconds = epoch, uint32_t mode = 1,
                 Point eye = origin) {
        Push push{site.location, mode, uint32_t(input.size())};
        size_t bytes = input.size() * sizeof(F4);
        check(bytes > 0 && bytes <= points.size, "point capacity exceeded");
        scene.options.x = float(seconds);
        auto offset = [](double x) { return std::floor(x / 10.); };
        double x = offset(eye.x), y = offset(eye.y);
        scene.grid = {{float(x), float(y), 1.f / 16384, 1.f / 16384},
                      {float(eye.x - 10. * x), float(eye.y - 10. * y), float(eye.z), 10}};
        V3 wind = basis.breeze.direction * site.wind;
        auto wrap = [](double m) { return float(m - 256. * std::floor(m / 256.)); };
        scene.breeze = {float(wind.x), float(wind.y), wrap(wind.x * seconds),
                        wrap(wind.y * seconds)};
#ifdef PRIOR
        for (int i = 0; i < bands; i++) {
            double c = std::cos(rotation[i]), s = std::sin(rotation[i]);
            scene.phase[i] = {float(std::remainder((eye.x * c + eye.y * s) / lengthScale[i], 1.)),
                              float(std::remainder((eye.y * c - eye.x * s) / lengthScale[i], 1.)),
                              0, 0};
        }
#else
        phase(scene.phase, eye);
#endif
        std::memcpy(uniforms.ptr, &scene, sizeof scene);
        std::memcpy(points.ptr, input.data(), bytes);
        auto cmd = frame.begin();
        waves.transform(cmd, seconds);
#ifdef STATECHECK_GUSTS
        Breeze source = basis.breeze;
        source.speed = site.wind;
        filters.update(cmd, 0, eye, scene.grid, source, wind * seconds);
#else
        filters.update(cmd);
#endif
        frame.mark("waves");
        pass.bind(cmd, 0, &push);
        vkCmdDispatch(cmd, (push.count + 63) / 64, 1, 1);
        frame.mark("surface");
        VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1;
        d.pMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &d);
        frame.submit();
        frame.wait();
        waveMs = frame.report.ms[0];
        surfaceMs = frame.report.ms[1];
        Batch result(input.size());
        std::memcpy(result.data(), results.ptr, bytes);
        for (auto v : result) {
            check(std::isfinite(v.x + v.y + v.z + v.w) && (mode == 3 || v.z >= 0),
                  "nonphysical result");
        }
        return result;
    }
};

Batch positions(size_t count, double span, int band = -1, double mpp = .001) {
    std::mt19937 generator(132705u);
    auto sample = [&]() { return float(span * ((generator() + .5) / 2147483648. - 1.)); };
    Batch q(count);
    for (auto &v : q) {
        v = {sample(), sample(), float(mpp), float(band)};
    }
    return q;
}

Batch shift(Batch q, V3 v) {
    for (auto &p : q) {
        p.x = float(p.x + v.x);
        p.y = float(p.y + v.y);
    }
    return q;
}

constexpr double sq(double a) {
    return a * a;
}

V3 slopes(F4 r) {
    return {r.x, r.y, 0.};
}

struct Energy {
    double resolved{}, unresolved{}, height{}, windward{};

    explicit Energy(const Batch &samples) {
        V3 d = Breeze{}.direction;
        for (auto v : samples) {
            resolved += norm2(slopes(v));
            unresolved += v.z;
            height += sq(v.w);
            windward += sq(dot(d, slopes(v)));
        }
        double n = samples.size();
        resolved /= n;
        unresolved /= n;
        height /= n;
        windward /= n;
    }

    double rms() const { return std::sqrt(resolved + unresolved); }
};

struct Correlation {
    double slope{}, height{}, relativeError{};

    Correlation(const Batch &a, const Batch &b) {
        check(a.size() == b.size(), "incompatible series");
        double s0 = 0, s1 = 0, h0 = 0, h1 = 0, e = 0;
        V3 x{}, y{};
        double p = 0, q = 0;
        for (size_t j = 0; j < a.size(); j++) {
            V3 u = slopes(a[j]), v = slopes(b[j]);
            x += u;
            y += v;
            p += a[j].w;
            q += b[j].w;
            s0 += norm2(u);
            s1 += norm2(v);
            slope += dot(u, v);
            h0 += sq(a[j].w);
            h1 += sq(b[j].w);
            height += double(a[j].w) * b[j].w;
            e += norm2(u - v);
        }
        double n = a.size();
        relativeError = std::sqrt(e / std::max(1.e-30, s0));
        auto normalize = [](double cross, double aa, double bb) {
            return cross / std::sqrt(std::max(1.e-35, aa * bb));
        };
        slope = normalize(slope - dot(x, y) / n, s0 - norm2(x) / n, s1 - norm2(y) / n);
        height = normalize(height - p * q / n, h0 - sq(p) / n, h1 - sq(q) / n);
    }
};

void bandsTest(Probe &probe, size_t count) {
    for (int i = 0; i < bands; i++) {
        double l = lengthScale[i], r = rotation[i];
        V3 x = l * V3{std::cos(r), std::sin(r), 0}, y = cross(zenith, x);
        auto q = positions(count, 4. * l, i);
        auto ref = probe.sample(q);
        Energy e(ref);
        std::printf("band %.0fm H/target %.5f slope/target %.5f along %.5f\n", l,
                    std::sqrt(e.height / probe.basis.energy[i].variance),
                    e.rms() / std::sqrt(probe.basis.energy[i].slope2), e.windward / e.resolved);
        double h = 0, s = 0;
        for (V3 lag : {x, y, x + y, x - y, 2. * x, 2. * y, 4. * x, 4. * y, .75 * x,
                       .75 * (.5 * x + .86602540378 * y)}) {
            Correlation c(ref, probe.sample(shift(q, lag)));
            h = std::max(h, std::abs(c.height));
            s = std::max(s, std::abs(c.slope));
        }
        std::printf("  spatial max |ACF| h %.5f slope %.5f", h, s);
#ifndef PRIOR
        check(h < .05 && s < .05, "FFT spatial repeat");
#endif
        for (double dt : {.033333333, 1., 60., 240., 480., 86400.}) {
            Correlation c(ref, probe.sample(q, deep, epoch + dt));
            std::printf("  %gs %.4f,%.4f", dt, c.height, c.slope);
#ifndef PRIOR
            if (dt >= 60.) {
                check(std::max(std::abs(c.height), std::abs(c.slope)) < .4, "temporal repeat");
            }
#endif
        }
        std::puts("");
        for (double lod : {-1., 1., 2., 3., 3.5, 4., 4.5, 5., 6.}) {
            for (auto &v : q) {
                v.z = float(l * std::exp2(lod) / N);
            }
            Energy m(probe.sample(q));
            check(std::abs(sq(m.rms()) / probe.basis.energy[i].slope2 - 1.) < .08,
                  "filtered wave energy");
            std::printf("  lod %.1f energy %.5f resolved %.5f\n", lod,
                        sq(m.rms()) / probe.basis.energy[i].slope2, m.resolved / sq(m.rms()));
        }
    }
}

double quantile(std::vector<double> v, double p) {
    std::sort(v.begin(), v.end());
    return v[size_t(std::round(p * (v.size() - 1)))];
}

void environmentTest(Probe &probe, size_t count) {
    auto q = positions(count, 1400., -1, .018);
    for (Site site : sites) {
        auto ref = probe.sample(q, site);
        auto gain = probe.sample(q, site, epoch, 2);
        Energy e(ref);
        std::vector<double> sigma;
        for (auto v : gain) {
            double ms =
                sq(v.x) * probe.basis.energy[0].slope2 + sq(v.y) * probe.basis.energy[1].slope2 +
                sq(v.z) * probe.basis.energy[2].slope2 + sq(v.w) * probe.basis.energy[3].slope2;
            sigma.push_back(std::sqrt(ms));
        }
        std::printf("%-8s U %.3f Hs %.5f sigma %.7f unresolved %.7f p05,50,95 %.7f %.7f %.7f\n",
                    site.name, site.wind * site.location.z, 4. * std::sqrt(e.height), e.rms(),
                    std::sqrt(e.unresolved), quantile(sigma, .05), quantile(sigma, .5),
                    quantile(sigma, .95));
        if (site.wind == 0.) {
            check(e.rms() == 0. && e.height == 0., "zero wind must be flat");
            continue;
        }
        double h = 0, s = 0;
        for (int i = 0; i < bands; i++) {
            V3 x = lengthScale[i] * V3{std::cos(rotation[i]), std::sin(rotation[i]), 0};
            for (V3 lag : {x, cross(zenith, x)}) {
                Correlation c(ref, probe.sample(shift(q, lag), site));
                h = std::max(h, std::abs(c.height));
                s = std::max(s, std::abs(c.slope));
            }
        }
        Correlation t(ref, probe.sample(q, site, epoch + 240.));
        std::printf("  spatial max |ACF| h %.5f slope %.5f 240s %.5f %.5f\n", h, s, t.height,
                    t.slope);
        std::printf("  slope ACF");
        for (double dt : {1. / 120., 1. / 30., .2, 1., 2., 8., 60., 480., 86400.}) {
            Correlation c(ref, probe.sample(q, site, epoch + dt));
            std::printf("  %.4gs %.4f", dt, c.slope);
        }
        std::puts("");
#ifndef PRIOR
        check(std::abs(t.slope) < .25 && s < .35, "whole surface repeat");
#endif
    }
}

void cameraTest(Probe &probe, size_t count) {
    auto q = positions(count, 20., -1, .018);
    auto ref = probe.sample(q);
    V3 shiftStep = unit(V3{.35, -.73, 0}) * (150. / 120.);
    double worst = 0.;
    for (int tick = 1; tick <= 24; tick++) {
        V3 d = shiftStep * tick;
        auto a = probe.sample(shift(q, -d), deep, epoch, 1, origin + d);
        Correlation c(ref, a);
        worst = std::max(worst, c.relativeError);
    }
    std::printf("camera 150 m/s, 120 Hz, frozen world worst relative RMS %.6f\n", worst);
    check(worst < .005, "camera-dependent surface drift");
}

#ifdef STATECHECK_GUSTS
void windTest(Probe &probe, size_t count) {
    auto q = positions(count, 100.);
    auto wind = probe.sample(q, deep, epoch, 3);
    const atmosphere::Gusts model;
    V3 d = Breeze{}.direction, side = cross(zenith, d);
    double error = 0., power = 0., largest = 0., energy[4]{};
    for (size_t i = 0; i < q.size(); i++) {
        V3 p{origin.x + q[i].x, origin.y + q[i].y, 10.};
        auto u = model.sample({dot(d, p), dot(side, p), p.z}, epoch * deep.wind);
        double delta = wind[i].w - u.x;
        error += sq(delta);
        power += sq(u.x);
        largest = std::max(largest, std::abs(delta));
        energy[0] += sq(wind[i].x);
        energy[1] += sq(wind[i].y);
        energy[2] += sq(wind[i].z);
        energy[3] += sq(wind[i].w);
    }
    double rms = std::sqrt(error / power);
    std::printf("72-mode flight wind vs GPU relative RMS %.6f peak %.6f sigma, lagged RMS", rms,
                largest);
    for (double e : energy) {
        std::printf(" %.5f", std::sqrt(e / count));
    }
    std::puts("");
    check(rms < .05, "wind field departs from flight");
    check(energy[0] < energy[1] && energy[1] < energy[2] && energy[2] < energy[3],
          "wind relaxation");
}
#endif

void timings(Probe &probe, size_t count) {
    for (double mpp : {.005, .06, .5, 4.}) {
        Batch q(count);
        for (size_t i = 0; i < count; i++) {
            q[i] = {float((int(i % 256) - 128) * mpp), float((int(i / 256) - 128) * mpp),
                    float(mpp), -1.f};
        }
        std::vector<double> wave, shade;
        for (int i = -20; i < 100; i++) {
            probe.sample(q, deep, epoch + i / 120., 0);
            if (i >= 0) {
                wave.push_back(probe.waveMs);
                shade.push_back(probe.surfaceMs);
            }
        }
        std::printf(
            "mpp %.3f %zu probes median/p95/p99 ms waves %.5f %.5f %.5f shade %.5f %.5f %.5f\n",
            mpp, count, quantile(wave, .5), quantile(wave, .95), quantile(wave, .99),
            quantile(shade, .5), quantile(shade, .95), quantile(shade, .99));
    }
}
} // namespace

int main(int argc, char **argv) try {
    bool full = argc > 1 && std::string_view(argv[1]) == "--measure";
    size_t count = full ? 65536 : 1024;
    Probe probe(count);
    auto p = positions(count, 16.);
    auto a = probe.sample(p);
    Energy e(a);
    std::printf("%zu samples RMS height %.6f slope %.6f unresolved %.6f\n", count,
                std::sqrt(e.height), e.rms(), std::sqrt(e.unresolved));
    check(e.rms() > .05 && e.rms() < .35, "unexpected wave power");
#ifdef STATECHECK_GUSTS
    windTest(probe, full ? 8192 : 1024);
#endif
    if (full) {
        bandsTest(probe, count);
        environmentTest(probe, count);
        cameraTest(probe, count);
        timings(probe, count);
    } else {
        auto b = probe.sample(p, sites[0]);
        check(Energy(b).rms() == 0., "calm must be flat");
        probe.sample(p, sites[2], epoch, 2);
    }
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
