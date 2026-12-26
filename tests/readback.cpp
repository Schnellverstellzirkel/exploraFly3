#include "gpu.hpp"
#include <cstdio>
#include <exception>
#include <initializer_list>

int main() try {
    fly::Gpu gpu;
    gpu.open();
    constexpr VkExtent2D dims{1019, 509};
    fly::Image image;
    image.create(gpu, dims, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    fly::Buffer copy;
    copy.create(gpu, 4ull * dims.width * dims.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (const auto seed : {17u, 198u, 72u}) {
        auto cmd = gpu.begin();
        image.transition(cmd, fly::colorWrite);
        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView = image.view;
        color.imageLayout = image.use.layout;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        for (unsigned i = 0; i < 4; i++) {
            color.clearValue.color.float32[i] = float(seed + 13 * i) / 255;
        }
        VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
        info.renderArea.extent = dims;
        info.layerCount = 1;
        info.colorAttachmentCount = 1;
        info.pColorAttachments = &color;
        vkCmdBeginRendering(cmd, &info);
        vkCmdEndRendering(cmd);
        image.readback(cmd, copy);
        gpu.finish(cmd);
        auto data = static_cast<const unsigned char *>(copy.ptr);
        for (size_t i = 0; i < copy.size; i++) {
            if (data[i] != seed + 13 * (i % 4)) {
                fprintf(stderr, "mismatch at byte %zu, found %u\n", i, data[i]);
                return 1;
            }
        }
    }
    printf("Readback passed · %llu bytes checked\n", 3ull * copy.size);
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
