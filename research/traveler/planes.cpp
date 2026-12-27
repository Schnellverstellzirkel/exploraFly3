#include "pass.hpp"
#include "space.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace fly;

namespace {
// Thirty-two orientations of the receiver's tangent plane, shallow walls,
// horizon tangencies, and occluding edges over the same family of planes.
bool check(const Gpu &gpu, int n) {
    constexpr uint32_t side = 192;
    constexpr double tick = 512. / 65535.;
    constexpr double pitch = .125;
    const double up = pitch / std::sqrt(1. - .16035 * .16035) / std::sqrt(17.);
    F4 strip{0.f, float(n), float(up), float(4. * up)};
    std::vector<uint16_t> depth(side * side * n * n);

    struct Truth {
        double centre;
        int covered;
    };

    std::vector<Truth> cases;
    std::mt19937 rng(114);
    auto rand = [&]() { return double(rng()) / (double(rng.max()) + 1.); };
    for (uint32_t row = 0; row < side; ++row) {
        for (uint32_t col = 0; col < side; ++col) {
            int mode = col % 4;
            double x = 0., y = 0.;
            if (mode == 1) {
                x = strip.z;
                y = strip.w;
            } else if (mode == 2) {
                double a = (row % 32) * pi / 16.;
                double slope = pitch * (.05 + 1.18 * rand());
                x = slope * std::cos(a);
                y = slope * std::sin(a);
            }
            double centre = (.32 + .24 * rand()) * 512.;
            double edge = rand() - .5;
            double angle = 2. * pi * rand();
            double gap = .26 + 4. * rand();
            int covered = 0;
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    double u = (i + .5) / n - .5, v = (j + .5) / n - .5;
                    bool hidden = mode == 3 && (u * std::cos(angle) + v * std::sin(angle) > edge);
                    covered += hidden;
                    double z = centre + u * x + v * y + (hidden ? gap : 0.);
                    depth[(row * n + j) * side * n + col * n + i] = uint16_t(std::lround(z / tick));
                }
            }
            cases.push_back({centre, covered});
        }
    }

    Image input, outputMap;
    input.upload(gpu, {side * n, side * n}, VK_FORMAT_R16_UNORM, depth.data(), depth.size() * 2);
    outputMap.create(gpu, {side, side}, VK_FORMAT_R32_UINT,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer packed;
    packed.create(gpu, side * side * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Pass solve;
    solve.compute(gpu, "solar_resolve.comp", {texture(input, gpu.nearest), output(outputMap)},
                  sizeof(F4));
    auto cmd = gpu.begin();
    outputMap.transition(cmd, storeOnly);
    solve.bind(cmd, 0, &strip);
    vkCmdDispatch(cmd, side / 8, side / 8, 1);
    outputMap.readback(cmd, packed);
    gpu.finish(cmd);
    auto code = static_cast<const uint32_t *>(packed.ptr);
    std::array<double, 3> falseShadow{}, worst{};
    unsigned boundaries = 0, misses = 0;
    for (size_t i = 0; i < cases.size(); ++i) {
        auto [z, k] = cases[i];
        double lo = (code[i] & 65535) * tick;
        double span = ((code[i] >> 16) & 4095) / 4095.;
        double hi = lo + 512. * span * span;
        double cover = (code[i] >> 28) / 16.;
        int mode = i % 4;
        if (mode < 3) {
            auto occ = [](double delta) {
                double t = std::clamp((delta - .022) / .022, 0., 1.);
                return t * t * (3. - 2. * t);
            };
            falseShadow[mode] += std::lerp(occ(lo - z), occ(hi - z), cover);
            worst[mode] = std::max(worst[mode],
                                   std::max(std::abs(lo - z), cover > 0. ? std::abs(hi - z) : 0.));
        } else if (k > 0 && k < n * n) {
            ++boundaries;
            if (cover != double(k) / (n * n) || lo > z + .125 || hi < z + .125) {
                ++misses;
            }
        }
    }
    std::printf("%d×%d. False occlusion for level, vertical and oblique planes", n, n);
    for (double a : falseShadow) {
        std::printf(" %.5f%%", a * 400. / cases.size());
    }
    std::printf(". Maximum depth deviation");
    for (double a : worst) {
        std::printf(" %.3f mm", a * 1000.);
    }
    std::printf(". Wrong step coverage %u/%u\n", misses, boundaries);
    return !misses && *std::max_element(worst.begin(), worst.end()) < .008;
}
} // namespace

int main() {
    Gpu gpu;
    gpu.open();
    bool ok = true;
    for (int n : {1, 2, 4}) {
        ok = check(gpu, n) && ok;
    }
    return ok ? 0 : 1;
}
