// Compare the workgroup reduction with an independent, source-first sum.
// Odd guide sizes exercise the partial tiles on both recording axes.
#include "optics.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
constexpr VkExtent2D grid{17, 9};
constexpr auto cells = grid.width * grid.height;

void check(const Gpu &gpu, unsigned pitchX, unsigned pitchY) {
    VkExtent2D size{grid.width * 4 * pitchX, grid.height * 4 * pitchY};
    std::vector<_Float16> hdr(size.width * size.height * 4);
    float expected[cells][4]{};
    auto sampledPair = [](unsigned i, unsigned pitch) {
        auto offset = i % (2 * pitch);
        return offset == pitch - 1 || offset == pitch;
    };
    for (unsigned y = 0; y < size.height; ++y) {
        for (unsigned x = 0; x < size.width; ++x) {
            unsigned i = x + size.width * y;
            auto p = &hdr[4 * i];
            // Binary fractions keep every intermediate sum exactly representable.
            unsigned d = i * 747796405u + 2891336453u;
            for (unsigned k = 0; k < 3; ++k)
                p[k] = _Float16(float((d >> (9 * k)) & 63) / 64.f);
            p[3] = _Float16(i % 43 == 0 ? .0625f : (i % 31 == 0 ? -2.f : 256.f));
            if (!sampledPair(x, pitchX) || !sampledPair(y, pitchY))
                continue;
            auto &site = expected[x / (4 * pitchX) + grid.width * (y / (4 * pitchY))];
            for (unsigned k = 0; k < 3; ++k)
                site[k] += float(p[k]) / 16.f;
            // A saturated near disc, a focused body marker or distant terrain.
            float bound = p[3] < 0.f ? 1.f / 512.f : (p[3] < 1.f ? 1.f : 0.f);
            site[3] = std::max(site[3], bound);
        }
    }

    Image source, history, guide;
    constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
    source.upload(gpu, size, format, hdr.data(), hdr.size() * sizeof(_Float16));
    history.create(gpu, size, format, VK_IMAGE_USAGE_STORAGE_BIT);
    guide.create(gpu, grid, format, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer copy;
    copy.create(gpu, cells * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Pass resolve;
    resolve.compute(gpu, "sensor_history.comp",
                    {texture(source, gpu.linear), texture(source, gpu.linear), output(history),
                     output(guide)},
                    sizeof(ResolveFrame));
    for (float wide : {0.f, 1.f}) {
        ResolveFrame frame{};
        frame.filter = {0, 0, 1, 1}; // Temporal cut and unit exposure.
        frame.sensor = {wide, 1, float(pitchX), float(pitchY)};
        auto cmd = gpu.begin();
        history.transition(cmd, storeOnly);
        guide.transition(cmd, storeOnly);
        resolve.bind(cmd, 0, &frame);
        vkCmdDispatch(cmd, (size.width + 15) / 16, (size.height + 15) / 16, 1);
        guide.readback(cmd, copy);
        gpu.finish(cmd);
        auto p = static_cast<const _Float16 *>(copy.ptr);
        for (auto &site : expected) {
            for (unsigned k = 0; k < 3; ++k)
                if (float(*p++) != site[k])
                    throw std::runtime_error("Incorrect light in guide");
            float z = site[3] == 1.f ? (wide ? 5.3f : 2.6f) : site[3];
            // Allow either directed or nearest rounding for the half-float disc.
            if (!(std::abs(float(*p++) - z) <= (z >= 1.f ? 1.f / 256.f : 0.f)))
                throw std::runtime_error("Incorrect aperture bound in guide");
        }
    }
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    for (auto y : {1u, 2u, 4u})
        for (auto x : {1u, 2u, 4u})
            check(gpu, x, y);
    std::printf("%u guide sites match across nine source pitches and two lenses\n", 18 * cells);
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
