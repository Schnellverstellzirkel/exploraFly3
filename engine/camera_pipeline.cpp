#include "camera_pipeline.hpp"
#include "recording_ray.hpp"
#include <algorithm>
#include <cmath>

namespace fly {
namespace {
struct GlarePush {
    float exposure, wide, scaleY, stepX;
    int32_t mode;
    float focusDiopter;
    int32_t pad1, pad2;
};
static_assert(sizeof(GlarePush) == 32);

struct VeilPush {
    F4 source; // Slopes at the sun and across the full sensor
    F4 sensor; // Gain, raw sample offsets in UV, horizontal guide step
    uint32_t rectified;
};
static_assert(sizeof(VeilPush) == 48);

// Each guide site samples four bilinear quads. They occupy integral
// texel pairs within a single 16-wide history tile at these pitches.
float guidePitch(uint32_t pixels, uint32_t sites) {
    for (unsigned pitch : {1u, 2u, 4u}) {
        if (pixels == sites * 4 * pitch) {
            return float(pitch);
        }
    }
    return 0.f;
}

VeilPush projectBeam(const Sampling &sampling, VkExtent2D size, float stepX,
                     Projection projection) {
    const V3 sun = sampling.solarDirection();
    const double height = sampling.sensorHeight();
    const double width = height * size.width / size.height;
    VeilPush frame{};
    frame.sensor.w = stepX;
    frame.rectified = projection == Projection::rectified;
    // Include a source whose centre lies just outside the active sensor.
    // The light reaching the pupil is measured in the raw image.
    auto overlaps = [&](double axis, double halfSpan) {
        return std::abs(axis) <= sun.y * halfSpan + .006 * std::hypot(1., halfSpan);
    };
    if (sun.y > 0. && overlaps(sun.x, width * .5) && overlaps(sun.z, height * .5)) {
        const auto &filter = sampling.data.filter;
        frame.source = {float(sun.x / sun.y), float(-sun.z / sun.y), float(width), float(height)};
        frame.sensor = {filter.w, filter.x / size.width, filter.y / size.height, stepX};
    }
    return frame;
}

VkImageMemoryBarrier2 imageBarrier(Image &img, Use next) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = img.use.stage;
    b.srcAccessMask = img.use.access;
    b.dstStageMask = next.stage;
    b.dstAccessMask = next.access;
    b.oldLayout = img.use.layout;
    b.newLayout = next.layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.handle;
    b.subresourceRange = img.range;
    img.use = next;
    return b;
}

void batchBarriers(VkCommandBuffer cmd, std::initializer_list<VkImageMemoryBarrier2> barriers) {
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = uint32_t(barriers.size());
    dep.pImageMemoryBarriers = barriers.begin();
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace

void CameraPipeline::allocateSensor(const Gpu &gpu, VkExtent2D size) {
    hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
}

void CameraPipeline::createOptics(const Gpu &gpu) {
    auto size = hdr.extent;
    optics.create(gpu, hdr, final);
    constexpr auto glareUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    // Fixed optical PSF grids persist across renderer resizes without reallocating.
    constexpr VkExtent2D quarter{480, 270}, wide{120, 68};
    glareTight.create(gpu, quarter, VK_FORMAT_R16G16B16A16_SFLOAT, glareUsage);
    detailGuide.create(gpu, quarter, VK_FORMAT_R16G16B16A16_SFLOAT, glareUsage);
    glareWide.create(gpu, wide, VK_FORMAT_R16G16B16A16_SFLOAT, glareUsage, 1, 1, 2);
    filterDetail.compute(gpu, "optics_bloom.comp",
                         {texture(glareTight, gpu.linear), output(detailGuide)}, sizeof(GlarePush));
    filterHalo.compute(gpu, "optics_bloom.comp",
                       {texture(detailGuide, gpu.linear), output(glareTight)}, sizeof(GlarePush));
    glareWidePass.compute(
        gpu, "optics_veil.comp",
        {texture(glareTight, gpu.linear), output(glareWide), texture(hdr, gpu.linear)},
        sizeof(VeilPush));
    for (auto &picture : recording) {
        picture.create(gpu, captureExtent(size), VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }
    for (unsigned i = 0; i < 2; ++i) {
        sensorHistory[i].compute(
            gpu, "sensor_history.comp",
            {texture(hdr, gpu.linear), texture(optics.history[i ^ 1], gpu.linear),
             output(optics.history[i]), output(glareTight)},
            sizeof(ResolveFrame));
        glareExtract[i].compute(gpu, "optics_bloom.comp",
                                {texture(optics.history[i], gpu.linear), output(glareTight)},
                                sizeof(GlarePush));
        footage[i].compute(
            gpu, gpu.nativeBgra ? "glasses.native.comp" : "glasses.comp",
            {texture(optics.history[i], gpu.linear), output(recording[i]),
             texture(recording[i ^ 1], gpu.linear), texture(glareTight, gpu.linear),
             texture(glareWide, gpu.linear), texture(detailGuide, gpu.linear), output(final)},
            sizeof(ResolveFrame));
        playback[i].compute(gpu, gpu.nativeBgra ? "playback.native.comp" : "playback.comp",
                            {texture(recording[i], gpu.linear), output(final)});
    }
}

void CameraPipeline::resolve(VkCommandBuffer cmd, uint32_t frame, bool temporal, bool glasses,
                             const Pass &display, Frame *timer, Projection projection) {
    auto size = hdr.extent;
    auto run = [](VkCommandBuffer commands, VkExtent2D dims) {
        vkCmdDispatch(commands, (dims.width + 7) / 8, (dims.height + 7) / 8, 1);
    };
    hdr.transition(cmd, sampled);
    if (optics.measure(cmd, frame)) {
        measure(timer, "meter");
    }
    const bool capture = temporal && glasses;
    if (!capture) {
        predicting = false;
        prepareDisplay(cmd, frame, temporal ? optics.target() : display, temporal ? 3 : 2, final,
                       timer);
    }
    if (temporal) {
        if (capture) {
            // Share only the linear history with the unaided lens. When
            // the guide quads line up, collect them in the same dispatch.
            const auto index = optics.write;
            const float wide = projection == Projection::wide ? 1.f : 0.f;
            const float focusD = projection == Projection::wide ? optics.focusDiopter() : 0.f;
            const float pitchX = guidePitch(size.width, glareTight.extent.width);
            const float pitchY = guidePitch(size.height, glareTight.extent.height);
            const bool aligned = pitchX > 0.f && pitchY > 0.f;
            auto history = optics.sampling.data;
            history.sensor = {wide, focusD, pitchX, pitchY};
            batchBarriers(cmd, {imageBarrier(optics.history[index ^ 1], sampled),
                                imageBarrier(optics.history[index], storeOnly),
                                imageBarrier(glareTight, storeOnly)});
            sensorHistory[index].bind(cmd, frame, &history);
            vkCmdDispatch(cmd, (size.width + 15) / 16, (size.height + 15) / 16, 1);
            optics.write ^= 1;

            auto parameters = optics.sampling.data;
            // Resolve has already consumed the jitter. These two components
            // describe the delivered lens for the subsequent recording pass.
            parameters.filter.x = wide;
            parameters.filter.y = focusD;
            // A zero sensor height invalidates both prediction and scan
            // motion at a cut. Otherwise it converts image UV to ray slopes.
            parameters.filter.z =
                predicting && parameters.filter.z < 1.f ? optics.sampling.sensorHeight() : 0.f;
            // Build multi-scale HDR optical lens PSF (1/4-res tight halation + dilated
            // autofocus CoC bound, and 1/16-res broad veiling glare) before glasses.comp.
            // Batch independent image transitions to eliminate redundant compute bubbles.
            const float aspect = float(size.width) / float(std::max(1u, size.height));
            const float aspectCorr = std::clamp((16.f / 9.f) / aspect, .5f, 2.f);
            const float scaleY = float(recording[index].extent.height) / 1080.f;
            GlarePush push{parameters.filter.w, parameters.filter.x, scaleY,
                           aspectCorr / float(glareTight.extent.width), 0, focusD, 0, 0};
            batchBarriers(cmd, {imageBarrier(optics.history[index], sampled),
                                imageBarrier(glareTight, aligned ? sampled : storeOnly),
                                imageBarrier(detailGuide, storeOnly),
                                imageBarrier(glareWide, storeOnly),
                                imageBarrier(recording[index ^ 1], sampled),
                                imageBarrier(recording[index], storeOnly)});
            if (!aligned) {
                glareExtract[index].bind(cmd, frame, &push);
                run(cmd, glareTight.extent);
                glareTight.transition(cmd, sampled);
            }

            push.mode = 1;
            filterDetail.bind(cmd, frame, &push);
            run(cmd, detailGuide.extent);

            push.mode = 2;
            batchBarriers(cmd, {imageBarrier(detailGuide, sampled),
                                imageBarrier(glareTight, storeOnly)});
            filterHalo.bind(cmd, frame, &push);
            run(cmd, glareTight.extent);

            const auto beam = projectBeam(optics.sampling, size, push.stepX, projection);
            glareTight.transition(cmd, sampled);
            glareWidePass.bind(cmd, frame, &beam);
            run(cmd, glareWide.extent);

            glareWide.transition(cmd, sampled);
            if (projection == Projection::wide && parameters.filter.z > 0.f) {
                prepareRecordingMotion(parameters, size);
            }
            // Only a display taller than the recording needs playback's
            // bilinear resampling. At 1:1, defer the prediction reference's
            // read transition until the next recording begins.
            const bool resample = recording[index].extent.height != size.height;
            if (resample) {
                // The inactive display binding still requires GENERAL.
                final.transition(cmd, storeOnly);
            } else {
                prepareDisplay(cmd, frame, footage[index], 6, final, timer);
            }
            footage[index].bind(cmd, frame, &parameters);
            run(cmd, recording[index].extent);
            predicting = true;
            if (resample) {
                recording[index].transition(cmd, sampled);
                prepareDisplay(cmd, frame, playback[index], 1, final, timer);
                playback[index].bind(cmd, frame);
                run(cmd, size);
            }
        } else {
            optics.draw(cmd, frame);
        }
    } else {
        display.bind(cmd, frame);
        run(cmd, size);
    }
    measure(timer, temporal ? "resolve" : "print");
}
} // namespace fly
