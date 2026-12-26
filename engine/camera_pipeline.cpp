#include "camera_pipeline.hpp"

namespace fly {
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
    for (auto &picture : recording) {
        picture.create(gpu, captureExtent(size), VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }
    for (unsigned i = 0; i < 2; ++i) {
        footage[i].compute(gpu, "glasses.comp",
                           {texture(optics.history[i], gpu.linear), output(recording[i]),
                            texture(recording[i ^ 1], gpu.linear)},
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
        const auto index = optics.write;
        optics.draw(cmd, frame, capture);
        if (capture) {
            // Lens, shutter and codec artifacts belong after temporal resolve.
            // Reuse the resolved history without ever feeding artifacts back.
            optics.history[index].transition(cmd, sampled);
            auto parameters = optics.sampling.data;
            // Resolve has already consumed the jitter. These two components
            // describe the delivered lens for the subsequent recording pass.
            parameters.filter.x = projection == Projection::wide ? 1.f : 0.f;
            parameters.filter.y = 0.f;
            if (!predicting) {
                parameters.filter.z = 1.f;
            }
            recording[index ^ 1].transition(cmd, sampled);
            recording[index].transition(cmd, storeOnly);
            footage[index].bind(cmd, frame, &parameters);
            run(cmd, recording[index].extent);
            predicting = true;
            recording[index].transition(cmd, sampled);
            prepareDisplay(cmd, frame, playback[index], 1, final, timer);
            playback[index].bind(cmd, frame);
            run(cmd, size);
        }
    } else {
        display.bind(cmd, frame);
        run(cmd, size);
    }
    measure(timer, temporal ? "resolve" : "print");
}
} // namespace fly
