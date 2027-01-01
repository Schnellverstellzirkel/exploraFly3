// Illuminate the real recording chain with a finite source and an occulting edge.
// Compare each readout with an identical raw image metered in the opposite direction.
#include "camera_pipeline.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;
namespace {
struct Change {
    double mean;
    int peak;
};

struct Bench {
    const Gpu &gpu;
    VkExtent2D size;
    CameraPipeline camera;
    Buffer input, copy;
    Bench(const Gpu &device, VkExtent2D dims) : gpu(device), size(dims) {
        camera.hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
                          VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        camera.final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
        camera.createOptics(gpu);
        size_t pixels = size.width * size.height;
        input.create(gpu, 8 * pixels, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        copy.create(gpu, 4 * pixels, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }

    const uint8_t *record(Camera view, V3 light, Projection lens) {
        auto &sampling = camera.optics.sampling;
        sampling.reset();
        sampling.advance(size, view, {}, {light, 1.}, 0.);
        sampling.data.sensor = {0, 0, 0, -1};
        auto cmd = gpu.begin();
        camera.hdr.transition(cmd, copyTo);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {size.width, size.height, 1};
        vkCmdCopyBufferToImage(cmd, input.handle, camera.hdr.handle, copyTo.layout, 1, &region);
        camera.resolve(cmd, 0, true, true, {}, nullptr, lens);
        camera.final.readback(cmd, copy);
        gpu.finish(cmd);
        return static_cast<const uint8_t *>(copy.ptr);
    }

    Change measure(Projection lens, double stop, double range, double offset, double fov) {
        constexpr double radius = .00465;
        constexpr double core2 = .006 * .006;
        double share = lens == Projection::rectified ? .003 : .009;
        Camera view;
        view.verticalFov = rad(fov);
        double pitch = 2. * std::tan(.5 * view.verticalFov) / size.height;
        double sx = offset * size.width * pitch;
        double sy = -.12 * size.height * pitch;
        V3 lamp = unit({sx, 1., -sy});
        auto out = static_cast<_Float16 *>(input.ptr);
        for (unsigned y = 0; y < size.height; ++y) {
            for (unsigned x = 0; x < size.width; ++x) {
                double dx = (x + .5 - .5 * size.width) * pitch;
                double dy = (y + .5 - .5 * size.height) * pitch;
                double level = .15, depth = -range;
                if (dx - sx > stop) {
                    auto ray = unit({dx, 1., -dy});
                    double chord2 = norm2(ray - lamp);
                    double disc = std::clamp(.5 + (radius - std::sqrt(chord2)) / pitch, 0., 1.);
                    double halo = 1. / (pi * std::log(1. + 4. / core2) * (chord2 + core2));
                    level += .65 * ((1. - share) * disc / (pi * radius * radius) + share * halo);
                    depth = 65000.;
                }
                std::fill_n(out, 3, _Float16(level));
                out[3] = _Float16(depth);
                out += 4;
            }
        }
        auto off = record(view, -lamp, lens);
        size_t pixels = size.width * size.height;
        std::vector<uint8_t> base(off, off + 4 * pixels);
        auto active = record(view, lamp, lens);
        size_t total = 0;
        int peak = 0;
        for (size_t i = 0; i < pixels; ++i) {
            if (active[4 * i + 3] != 255) {
                throw std::runtime_error("Incomplete recording");
            }
            for (int c = 0; c < 3; ++c) {
                int change = std::abs(int(active[4 * i + c]) - base[4 * i + c]);
                total += change;
                peak = std::max(peak, change);
            }
        }
        return {total / (3. * pixels), peak};
    }
};
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    for (auto dims : {VkExtent2D{637, 359}, {392, 611}, {1920, 1080}, {2304, 1296}}) {
        Bench rig(gpu, dims);
        for (auto lens : {Projection::wide, Projection::rectified}) {
            auto shadow = rig.measure(lens, .05, .32, -.18, 38.);
            auto distant = rig.measure(lens, .009, 15., -.18, 38.);
            auto grazing = rig.measure(lens, .009, .32, -.18, 38.);
            auto full = rig.measure(lens, -1., .32, -.18, 38.);
            auto border = rig.measure(lens, -1., .32, .5, 38.);
            auto outside = rig.measure(lens, -1., .32, .54, 38.);
            auto zoom = rig.measure(lens, -1., .32, 0., 9.);
            std::printf(
                "%u x %u %s  hidden %d/%d/%d  grazing %.4f  full %.4f  edge %.4f  zoom %d\n",
                dims.width, dims.height, lens == Projection::wide ? "wide" : "rectified",
                shadow.peak, distant.peak, outside.peak, grazing.mean, full.mean, border.mean,
                zoom.peak);
            if (shadow.peak || distant.peak || outside.peak || !(grazing.mean > .01) ||
                !(full.mean > grazing.mean) || !(border.mean > .01) || !(border.mean < full.mean) ||
                zoom.peak < 10 || std::max({zoom.peak, full.peak, grazing.peak}) >= 140) {
                throw std::runtime_error("Solar response outside expected bounds");
            }
        }
    }
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
