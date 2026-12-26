#include "clouds.hpp"
#include <bit>
#include <cstdio>
#include <exception>
#include <vector>
#include <algorithm>
#include <cmath>

using namespace fly;

int main() try {
    Weather w;
    double peak = 0, naive = 0, absolute = 0;
    for (double t : {1e-3, 10., 300., 20000., 1e6}) {
        for (int i = 0; i < 128; i++) {
            Point eye{1.2e6 * std::sin(i), 8.e5 * std::cos(i), 700.};
            auto p = w.phase(eye, t).xyz();
            auto moved = w.phase(eye + w.wind * .5, t + .5).xyz();
            peak = std::max({peak, std::abs(std::remainder(p.x - moved.x, Clouds::period)),
                             std::abs(std::remainder(p.y - moved.y, Clouds::period))});
            absolute = std::max(
                absolute, std::abs(std::remainder(eye.x - t * w.wind.x - p.x, Clouds::period)));
            naive = std::max(naive, std::abs(std::remainder(float(eye.x - t * w.wind.x) - moved.x,
                                                            Clouds::period)));
        }
    }
    printf("Cloud advection peak residual %.6g m · absolute %.6g m · naive %.6g m\n", peak,
           absolute, naive);
    if (peak > .002 || absolute > .0005) {
        return 1;
    }
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    constexpr int n = int(c.width), h = int(c.slices);
    Pass check;
    Image map;
    map.create(gpu, {n, n}, VK_FORMAT_R8G8B8A8_UNORM,
               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    check.compute(gpu, "cloudcheck.comp", {texture(c.body, gpu.repeat), output(map)});
    Buffer copy;
    copy.create(gpu, n * n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frame f;
    f.create(gpu, 0);
    auto a = static_cast<unsigned char *>(copy.ptr);
    std::vector<double> timings;
    double prev = -1.;
    for (double cover : {0., .15, .25, .3, .35, .4, .45, .5, .55, .65, .75, .9, 1.}) {
        auto cmd = f.begin();
        for (int i = 0; i < 2; ++i) {
            c.fill(cmd, cover);
            f.mark("fill");
        }
        map.transition(cmd, storeOnly);
        check.bind(cmd, 0);
        vkCmdDispatch(cmd, n / 8, n / 8, 1);
        map.readback(cmd, copy);
        f.submit();
        f.wait();
        timings.push_back(f.report.ms[1]);
        std::vector<int> bottoms, tops;
        int bad = 0;
        double od = 0.;
        for (int k = 0; k < n * n; ++k) {
            int bottom = a[4 * k + 1], top = int(a[4 * k + 2]) - 1;
            if (bottom == 0 || top == h - 1) {
                bad++;
            }
            if (a[4 * k]) {
                bottoms.push_back(bottom);
                tops.push_back(top);
                od += (a[4 * k + 3] / 255.) * double(h);
            }
        }
        double x = double(tops.size()) / double(n * n);
        auto quantile = [](std::vector<int> &s, double p) {
            if (s.empty()) {
                return -1;
            }
            auto where = s.begin() + int(p * (s.size() - 1));
            std::nth_element(s.begin(), where, s.end());
            return *where;
        };
        printf("cover %.2f actual %.4f top %2d %2d %2d bottom %2d %2d %2d mean thickness %.1f "
               "samples · edge %d\n",
               cover, x, quantile(tops, .1), quantile(tops, .5), quantile(tops, .9),
               quantile(bottoms, .1), quantile(bottoms, .5), quantile(bottoms, .9),
               od / std::max<size_t>(1, tops.size()), bad);
        if (x < prev || bad || std::abs(x - cover) > .018) {
            return 2;
        }
        prev = x;
    }
    std::sort(timings.begin(), timings.end());
    printf("Cloud formation p50 %.4f ms at %d² × %d\n", timings[timings.size() / 2], n, h);
    constexpr int resolution = 128;
    Image probe;
    probe.create(gpu, {resolution, resolution}, VK_FORMAT_R16G16B16A16_SFLOAT,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass compare;
    compare.compute(gpu, "cloudprobe.comp",
                    {texture(c.body, gpu.repeat), texture(c.shade, gpu.repeat), output(probe),
                     texture(c.eddies, gpu.repeat)},
                    4 * sizeof(F4));
    Buffer raw;
    raw.create(gpu, resolution * resolution * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Buffer atlas[5];
    for (int k = 0; k < 5; k++) {
        atlas[k].create(gpu, 4 * (384 >> k) * (384 >> k), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    for (double deg : {90., 49., 25., 13., 7., 3.}) {
        V3 sun = orientation(rad(245.), rad(deg)).forward;
        auto params = std::array<F4, 4>{pack(sun), w.phase({12867., -12046., 2258.}, 668.)};
        auto cmd = f.begin();
        if (!c.update(cmd, sun, .4) || c.update(cmd, sun, .4)) {
            return 3;
        }
        f.mark("shadow");
        compare.bind(cmd, 0, params.data());
        probe.transition(cmd, storeOnly);
        vkCmdDispatch(cmd, resolution / 8, resolution / 8, 1);
        probe.readback(cmd, raw);
        for (int k = 0; k < 5; k++) {
            c.shade.readback(cmd, atlas[k], k + 1);
        }
        c.shade.transition(cmd, sampled);
        f.submit();
        f.wait();
        double err[2]{}, simple[2]{}, maxErr[2]{}, bias[2]{}, drift = 0.;
        auto values = static_cast<uint16_t *>(raw.ptr);
        constexpr int rays = resolution * resolution;
        auto val = [](uint16_t x) { return double(std::bit_cast<_Float16>(x)); };
        for (int i = 0; i < rays; i++) {
            double T = val(values[i * 4 + 1]), estimate = val(values[i * 4]),
                   ramp = val(values[i * 4 + 2]), delta = val(values[i * 4 + 3]);
            if (!std::isfinite(T + estimate + ramp + delta) || estimate < 0. || estimate > 1.) {
                return 4;
            }
            int k = i & 1;
            bias[k] += (estimate - T) * 2 / rays;
            err[k] += std::abs(estimate - T) * 2 / rays;
            simple[k] += std::abs(ramp - T) * 2 / rays;
            maxErr[k] = std::max(maxErr[k], std::abs(estimate - T));
            drift = std::max(drift, delta);
        }
        double peakBudget = 0., reference = 0., driftSpread = 0.;
        for (int k = 0; k < 5; k++) {
            auto q = static_cast<uint8_t *>(atlas[k].ptr);
            double split = 0., down = 0.;
            int count = (384 >> k) * (384 >> k);
            for (int j = 0; j < count; j++) {
                split += double(q[4 * j] + q[4 * j + 2] + q[4 * j + 3]) / 255.;
                down += double(q[4 * j]) / 255.;
            }
            peakBudget = std::max(peakBudget, std::abs(split / count - 1.));
            if (k == 0) {
                reference = down / count;
            }
            driftSpread = std::max(driftSpread, std::abs(down / count - reference));
        }
        printf("  energy balance %.5f · integrated solar diffuse %.4f, spread drift %.5f\n",
               peakBudget, reference, driftSpread);
        if (err[0] > .01 || err[1] > .04 || drift > .005 || peakBudget > .003 ||
            driftSpread > .004) {
            return 5;
        }
        printf("sun %2.0f° cloud shadow %.4f ms · ground MAE %.4f max %.3f bias %.4f · inside MAE "
               "%.4f vs %.4f ramp peak %.3f · drift %.4g\n",
               deg, f.report.ms[0], err[0], maxErr[0], bias[0], err[1], simple[1], maxErr[1],
               drift);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
