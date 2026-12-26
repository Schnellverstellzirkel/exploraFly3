#include "material.hpp"
#include "pass.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;
using Vec = std::array<float, 4>;

struct Settings {
    Vec anchor, slope, optics, survey, sun, period;
};

struct Scene {
    const char *name;
    Vec slope, survey, period;
};

struct Pixel {
    float light, albedo, snow, specular;
};

struct Correlation {
    double x = 0, y = 0, xx = 0, yy = 0, xy = 0;

    void add(double a, double b) {
        x += a;
        y += b;
        xx += a * a;
        xy += a * b;
        yy += b * b;
    }

    double compare(double n) const {
        double pq = (xx - x * x / n) * (yy - y * y / n);
        return pq > 1.e-16 ? (xy - x * y / n) / std::sqrt(pq) : 0.;
    }
};

double sq(double x) {
    return x * x;
}
} // namespace

int main() try {
    using namespace fly;
    Gpu gpu;
    gpu.open();
    Image stone, strata, debris;
    loadMaterial(gpu, stone, "assets/rock.mat.zst");
    loadMaterial(gpu, strata, "assets/strata.mat.zst");
    loadMaterial(gpu, debris, "assets/talus.mat.zst");
    constexpr int n = 64, count = n * n, layers = 23;
    Buffer result;
    result.create(gpu, sizeof(Pixel) * count * layers, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "geologycheck.comp",
                 {texture(stone, gpu.repeat), texture(strata, gpu.repeat),
                  texture(debris, gpu.repeat), storage(result)},
                 sizeof(Settings));
    constexpr Vec strike = {140.124708f, 97.659762f, 46.439607f, 0};
    constexpr std::array cases{
        Scene{"cliff", {.65f, .67f, .33f, .71f}, {.08f, 0, 0, .58f}, strike},
        Scene{"phase", {-.611f, .715f, .34f, .71f}, {.08f, 0, 0, .58f}, strike},
        Scene{"scree", {0, .55f, .84f, .34f}, {.10f, 0, 0, .58f}, {59, 0, 0, 0}},
        Scene{"moss", {-.45f, -.2f, .85f, .52f}, {.61f, 0, 0, .42f}, strike},
        Scene{"patch", {.44f, .56f, .71f, .43f}, {.12f, .58f, 0, .71f}, strike},
        Scene{"ice", {.59f, .69f, .41f, .3f}, {.0f, 1, 0, 1}, strike}};
    int groups = 0;
    double bias = 0, err = 0, temporal = 0, energy = 0, peak = 0;
    printf("class   cos  pitch  mean    bias    rms    motion   corr   snow    spec   peak\n");
    for (auto c : cases) {
        for (float cosine : {.12f, .25f, .5f, .95f}) {
            for (float spacing : {.03f, .30f, 1.f, 4.f}) {
                Settings params{{15639.f, 8095.f, 1217.f, 0}, c.slope,
                                {cosine, spacing, 0, 0},      c.survey,
                                {.48f, -.36f, .8f, 0},        c.period};
                auto cmd = gpu.begin();
                pass.bind(cmd, 0, &params);
                vkCmdDispatch(cmd, n / 8, n / 8, layers);
                gpu.finish(cmd);
                const auto *pixels = static_cast<const Pixel *>(result.ptr);
                for (int i = 0; i < layers * count; i++) {
                    auto v = pixels[i];
                    if (!(v.specular >= 0 && std::isfinite(v.light) && v.light >= 0)) {
                        throw std::runtime_error("Invalid surface response");
                    }
                }
                double average = 0, error = 0, ms = 0, diff = 0, snow = 0, spec = 0, high = 0;
                Correlation phase;
                for (int i = 0; i < count; i++) {
                    auto &a = pixels[i];
                    double sum = 0, moved = 0;
                    for (int j = 0; j < 20; j++) {
                        double l = pixels[(2 + j) * count + i].light;
                        if (j % 5 < 4) {
                            sum += l / 16.;
                        }
                        if (j % 5 > 0) {
                            moved += l / 16.;
                        }
                    }
                    average += a.albedo;
                    error += a.light - sum;
                    ms += sq(a.light - sum);
                    diff += sq((pixels[count + i].light - a.light) - (moved - sum));
                    phase.add(a.albedo, pixels[22 * count + i].albedo);
                    snow += a.snow;
                    spec += a.specular;
                    high = std::max(high, double(a.specular));
                }
                groups++;
                bias += error / count;
                err += ms / count;
                temporal += diff / count;
                energy += spec / count;
                peak = std::max(peak, high);
                printf("%-5s  %.2f  %.2f  %.4f  %+.4f  %.4f  %.4f  %+.3f  %.3f  %.4f  %.4f\n",
                       c.name, cosine, spacing, average / count, error / count,
                       std::sqrt(ms / count), std::sqrt(diff / count), phase.compare(count),
                       snow / count, spec / count, high);
            }
        }
    }
    printf("%d cases · bias %+.5f · RMS %.5f · motion %.5f · specular %.6f peak %.4f\n", groups,
           bias / groups, std::sqrt(err / groups), std::sqrt(temporal / groups), energy / groups,
           peak);
    if (!(std::abs(bias / groups) < .05 && std::sqrt(err / groups) < .18 &&
          std::sqrt(temporal / groups) < .15)) {
        throw std::runtime_error("Surface integration diverged");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
