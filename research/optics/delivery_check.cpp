// Grey edges, recording cadence, neutral exposure sweeps and alternating
// cuts through the game recording pipeline. See edge_motion.md.
#include "camera_pipeline.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
// Two grey steps at the same field radius, one facing each direction.
// The near-axis copy tests the part of the footprint without a radial tail.
void steps(const Gpu &gpu) {
    constexpr VkExtent2D size{1920, 1080};
    constexpr unsigned count = size.width * size.height;
    std::vector<_Float16> light(count * 4);
    for (unsigned y = 0; y < size.height; ++y) {
        for (unsigned x = 0; x < size.width; ++x) {
            unsigned index = 4 * (y * size.width + x);
            bool bright = (x >= 192 && x < 992) || x >= 1728;
            float level = bright == (y < 540) ? .55f : .03f;
            std::fill_n(&light[index], 3, _Float16(level));
            light[index + 3] = _Float16(130);
        }
    }
    CameraPipeline camera;
    camera.hdr.upload(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT, light.data(),
                      light.size() * sizeof(_Float16));
    camera.final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    camera.createOptics(gpu);
    Buffer copy;
    copy.create(gpu, count * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (auto lens : {Projection::wide, Projection::rectified}) {
        auto capture = [&](float t) {
            // Repeat the same sampling phase and cut prediction. The
            // only difference is the instant of sensor readout.
            auto &sampling = camera.optics.sampling;
            sampling.reset();
            sampling.advance(size, {}, {}, {}, 0.);
            sampling.data.filter.w = 1.f;
            sampling.data.sensor = {0, 0, 0, -1.f - t};
            auto cmd = gpu.begin();
            camera.resolve(cmd, 0, true, true, {}, nullptr, lens);
            camera.final.readback(cmd, copy);
            gpu.finish(cmd);
            return static_cast<const uint8_t *>(copy.ptr);
        };
        auto pixels = capture(0.f);
        auto blue = [&](int x, int y) {
            double total = 0.;
            for (int j = y; j < y + 32; ++j) {
                for (int i = x - 5; i < x + 5; ++i) {
                    const auto *p = pixels + 4 * (j * int(size.width) + i);
                    total += p[2] - (.2126 * p[0] + .7152 * p[1] + .0722 * p[2]);
                }
            }
            return total / 320.;
        };
        double inner = blue(192, 460), outer = blue(192, 588);
        double centre = blue(992, 460), mirror = blue(1728, 588);
        std::printf("Neutral step B-Y inside %.2f outside %.2f centre %.2f mirror %.2f\n",
                    inner, outer, centre, mirror);
        if (inner < 3. || outer > -2. || std::abs(centre) > 2. || std::abs(mirror - inner) > 3.) {
            throw std::runtime_error("Expected a mirrored chromatic displacement");
        }
        std::vector<uint8_t> first(pixels, pixels + 4 * count);
        if (!std::equal(first.begin(), first.end(), capture(1.f / 240))) {
            throw std::runtime_error("Readout changed within a recording interval");
        }
        auto next = capture(1.f / 30);
        unsigned changed = 0;
        for (int y = 80; y < 460; ++y) {
            auto row = 4 * y * size.width;
            for (int x = 440; x < 820; ++x) {
                if (first[row + 4 * x] != next[row + 4 * x])
                    throw std::runtime_error("Flat field changed between readouts");
            }
            for (int x = 988; x < 996; ++x)
                changed += first[row + 4 * x] != next[row + 4 * x];
        }
        std::printf("New readout changed %u edge pixels\n", changed);
        if (changed < 100)
            throw std::runtime_error("Readout failed to renew on the step");
    }
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    steps(gpu);
    constexpr VkExtent2D size{143, 79}; // Both axes end in partial workgroups.
    constexpr unsigned count = size.width * size.height;
    CameraPipeline camera;
    camera.hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    camera.final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    camera.createOptics(gpu);
    Buffer copy;
    copy.create(gpu, count * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](float level, float compression, bool cut, Projection projection) {
        auto &sampling = camera.optics.sampling;
        if (cut) {
            sampling.reset();
        }
        sampling.advance(size, {}, {}, {}, 0.);
        sampling.data.filter.w = 1.f;
        sampling.data.sensor = {compression, 0, 0, -1};
        auto cmd = gpu.begin();
        camera.hdr.transition(cmd, copyTo);
        VkClearColorValue light{{level, level, level, 130.f}};
        vkCmdClearColorImage(cmd, camera.hdr.handle, copyTo.layout, &light, 1, &camera.hdr.range);
        camera.resolve(cmd, 0, true, true, {}, nullptr, projection);
        camera.final.readback(cmd, copy);
        gpu.finish(cmd);
        return static_cast<const uint8_t *>(copy.ptr);
    };

    int reversal = 0, tint = 0, black = 0, white = 255;
    std::vector<int> previous(count);
    for (auto lens : {Projection::wide, Projection::rectified}) {
        for (float strength : {0.f, 1.f}) {
            std::fill(previous.begin(), previous.end(), 0);
            for (int i = 0; i <= 144; ++i) {
                float value = i == 0 ? 0.f : std::exp2(i / 10.f - 13.f);
                auto data = render(value, strength, true, lens);
                for (unsigned j = 0; j < count; ++j, data += 4) {
                    if (data[3] != 255) {
                        throw std::runtime_error("Partial workgroup missed a pixel");
                    }
                    int lo = std::min({data[0], data[1], data[2]});
                    int hi = std::max({data[0], data[1], data[2]});
                    tint = std::max(tint, hi - lo);
                    reversal = std::max(reversal, previous[j] - lo);
                    previous[j] = lo;
                    if (i == 0) {
                        black = std::max(black, hi);
                    } else if (i == 144) {
                        white = std::min(white, lo);
                    }
                }
            }
            // Exercise prediction, then cut from a bright frame to black.
            render(2.f, strength, false, lens);
            auto clear = render(0.f, strength, true, lens);
            for (unsigned j = 0; j < count; ++j, clear += 4) {
                black = std::max<int>(black, std::max({clear[0], clear[1], clear[2]}));
            }
        }
    }
    std::printf("Worst reversal %d, neutral spread %d, peak black %d, minimum white %d\n",
                reversal, tint, black, white);
    return reversal <= 1 && tint <= 1 && black <= 1 && white >= 254 ? 0 : 1;
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
