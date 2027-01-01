#include "resident_resize.hpp"
#include "renderer.hpp"
#include <stdexcept>
#include <utility>

namespace fly {
namespace {
bool same(VkExtent2D a, VkExtent2D b) {
    return a.width == b.width && a.height == b.height;
}

void swapImage(Image &a, Image &b) noexcept {
    using std::swap;
    swap(a.device, b.device);
    swap(a.handle, b.handle);
    swap(a.memory, b.memory);
    swap(a.view, b.view);
    swap(a.format, b.format);
    swap(a.extent, b.extent);
    swap(a.range, b.range);
    swap(a.use, b.use);
}

void swapBuffer(Buffer &a, Buffer &b) noexcept {
    using std::swap;
    swap(a.device, b.device);
    swap(a.handle, b.handle);
    swap(a.memory, b.memory);
    swap(a.size, b.size);
    swap(a.ptr, b.ptr);
}

void rebindBuffer(const Pass &pass, uint32_t binding, const Buffer &buffer, VkDeviceSize stride) {
    VkWriteDescriptorSet writes[framesInFlight]{};
    VkDescriptorBufferInfo infos[framesInFlight]{};
    for (uint32_t frame = 0; frame < framesInFlight; ++frame) {
        infos[frame] = {buffer.handle, stride * frame, stride};
        auto &w = writes[frame];
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = pass.sets[frame];
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &infos[frame];
    }
    vkUpdateDescriptorSets(pass.device, framesInFlight, writes, 0, nullptr);
}

template <size_t N> void rebind(const Pass &pass, const Binding (&images)[N]) {
    VkWriteDescriptorSet writes[N * framesInFlight]{};
    uint32_t count = 0;
    for (auto set : pass.sets) {
        for (const auto &spec : images) {
            auto &w = writes[count++];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set;
            w.dstBinding = spec.slot;
            w.descriptorCount = 1;
            w.descriptorType = spec.type;
            w.pImageInfo = &spec.image;
        }
    }
    vkUpdateDescriptorSets(pass.device, count, writes, 0, nullptr);
}
} // namespace

void resizeRenderer(Renderer &r, const Gpu &gpu, VkExtent2D size) {
    if (!size.width || !size.height || same(size, r.hdr.extent)) {
        return;
    }
    const auto &limits = gpu.properties.limits;
    if (!r.hdr.handle || r.hdr.device != gpu.device ||
        size.width > std::min({limits.maxImageDimension2D, limits.maxFramebufferWidth,
                               limits.maxViewportDimensions[0]}) ||
        size.height > std::min({limits.maxImageDimension2D, limits.maxFramebufferHeight,
                                limits.maxViewportDimensions[1]})) {
        throw std::invalid_argument("Invalid renderer resize");
    }
    // Allocate all replacements first. A failed allocation leaves the old
    // renderer, image layouts and descriptors intact.
    constexpr auto depthUsage =
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    constexpr auto colorUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    Image depth, crest, hdr, final, history[2], mirrorZ, mirror, cloudView, cloudMirror;
    Image depthTiles;
    Mip mips[4];
    Image recording[2];
    Buffer newLandTiles;
    const uint32_t neededTiles = ((size.width + 7) / 8) * ((size.height + 7) / 8);
    VkDeviceSize newTileStride = r.landTileStride;
    if (neededTiles > r.landTileCapacity) {
        const VkDeviceSize ssboAlign =
            std::max<VkDeviceSize>(256, gpu.properties.limits.minStorageBufferOffsetAlignment);
        VkDeviceSize bytes = r.tileBytes(neededTiles);
        newTileStride = (bytes + ssboAlign - 1) / ssboAlign * ssboAlign;
        newLandTiles.create(gpu, newTileStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            false);
    }
    auto capture = Renderer::captureExtent(size);
    bool different = !same(capture, r.recording[0].extent);
    if (different) {
        for (auto &picture : recording) {
            picture.create(gpu, capture, r.recording[0].format, colorUsage);
        }
    }
    depth.create(gpu, size, r.depth.format, depthUsage);
    crest.create(gpu, size, r.crestZ.format, depthUsage);
    hdr.create(gpu, size, r.hdr.format, colorUsage | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    final.create(gpu, size, r.final.format,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    for (auto &h : history) {
        h.create(gpu, size, r.optics.history[0].format, colorUsage);
    }

    VkExtent2D reflected = mirrorSize(size);
    if (r.clouds.rays.pipeline) {
        Clouds::allocateViews(gpu, size, reflected, cloudView, cloudMirror);
    }
    VkExtent2D grid = Forest::depthExtent(size);
    if (r.forest.reduceDepth.pipeline && !same(grid, r.forest.depthTiles.extent)) {
        depthTiles.create(gpu, grid, r.forest.depthTiles.format, colorUsage);
    }
    if (!same(reflected, r.mirror.extent)) {
        mirrorZ.create(gpu, reflected, r.mirrorZ.format, depthUsage);
        mirror.create(gpu, reflected, r.mirror.format, colorUsage, 4);
        rebind(r.reflection,
               {slot(1, texture(mirrorZ, gpu.nearest)), slot(4, mips[0].target(mirror, 0)),
                slot(8, mips[1].target(mirror, 1)), slot(9, mips[2].target(mirror, 2)),
                slot(10, mips[3].target(mirror, 3))});
        for (int i = 0; i < 4; i++) {
            std::swap(r.mirrorMips[i].device, mips[i].device);
            std::swap(r.mirrorMips[i].view, mips[i].view);
        }
        swapImage(r.mirrorZ, mirrorZ);
        swapImage(r.mirror, mirror);
    }

    // Dynamic rendering derives render areas, viewports and scissors from
    // current targets. Only descriptors which reference old views change.
    if (r.forest.reduceDepth.pipeline) {
        // Even when the rounded 16x16 tile grid survives a small resize,
        // its input is the new full-resolution opaque depth view.
        rebind(r.forest.reduceDepth, {slot(0, texture(depth, gpu.nearest))});
        if (depthTiles.handle) {
            rebind(r.forest.reduceDepth, {slot(1, output(depthTiles))});
            rebind(r.forest.canopy, {slot(18, texture(depthTiles, gpu.nearest))});
            rebind(r.forest.boughs, {slot(18, texture(depthTiles, gpu.nearest))});
            swapImage(r.forest.depthTiles, depthTiles);
        }
    }
    if (r.clouds.rays.pipeline) {
        const auto &mirrorDepth = r.clouds.hasMirrorDepth ? r.mirrorZ : r.clouds.slabs;
        rebind(r.clouds.rays,
               {slot(4, output(cloudView)), slot(5, output(cloudMirror)),
                slot(6, texture(r.clouds.hasDepth ? depth : r.clouds.slabs, gpu.nearest)),
                slot(7, texture(mirrorDepth, gpu.nearest))});
        rebind(r.landSky, {slot(21, texture(cloudView, gpu.linear))});
        rebind(r.landWater, {slot(21, texture(cloudView, gpu.linear))});
        rebind(r.landFoliage, {slot(21, texture(cloudView, gpu.linear))});
        rebind(r.landTerrain, {slot(21, texture(cloudView, gpu.linear))});
        rebind(r.shade, {slot(21, texture(cloudView, gpu.linear))});
        rebind(r.reflection, {slot(18, texture(cloudMirror, gpu.linear))});
        if (r.villages.useCloudLayer && r.villages.surface.pipeline) {
            rebind(r.villages.shade, {slot(7, texture(cloudView, gpu.linear))});
            rebind(r.villages.surface, {slot(7, texture(cloudView, gpu.linear))});
        }
        if (r.forest.canopy.pipeline) {
            rebind(r.forest.canopy, {slot(7, texture(cloudView, gpu.linear))});
            rebind(r.forest.boughs, {slot(7, texture(cloudView, gpu.linear))});
        }
        for (auto *pass : {&r.shore.stone, &r.shore.shrub, &r.shore.contact}) {
            if (pass->pipeline) {
                rebind(*pass, {slot(8, texture(cloudView, gpu.linear))});
            }
        }
        swapImage(r.clouds.view, cloudView);
        swapImage(r.clouds.mirror, cloudMirror);
    }
    if (newLandTiles.handle) {
        rebindBuffer(r.landClassify, 6, newLandTiles, newTileStride);
        rebindBuffer(r.landSky, 18, newLandTiles, newTileStride);
        rebindBuffer(r.landWater, 18, newLandTiles, newTileStride);
        rebindBuffer(r.landFoliage, 18, newLandTiles, newTileStride);
        rebindBuffer(r.landTerrain, 18, newLandTiles, newTileStride);
        rebindBuffer(r.shade, 18, newLandTiles, newTileStride);
        swapBuffer(r.landTiles, newLandTiles);
        r.landTileCapacity = neededTiles;
        r.landTileStride = newTileStride;
    }
    rebind(r.wingMist.pass, {slot(2, texture(depth, gpu.nearest))});
    rebind(r.landClassify,
           {slot(1, texture(depth, gpu.nearest)), slot(2, texture(crest, gpu.nearest)),
            slot(4, texture(hdr, gpu.nearest))});
    rebind(r.landSky, {slot(4, output(hdr))});
    rebind(r.landWater,
           {slot(1, texture(depth, gpu.nearest)), slot(4, output(hdr)),
            slot(10, texture(r.mirror, gpu.linear)), slot(12, texture(crest, gpu.nearest))});
    rebind(r.landFoliage, {slot(1, texture(depth, gpu.nearest)), slot(4, output(hdr))});
    // Both terrain pipelines own the full surface descriptor set,
    // including the views only the mixed water path samples.
    for (const Pass *pass : {&r.landTerrain, &r.shade}) {
        rebind(*pass,
               {slot(1, texture(depth, gpu.nearest)), slot(4, output(hdr)),
                slot(10, texture(r.mirror, gpu.linear)), slot(12, texture(crest, gpu.nearest))});
    }
    if (r.shore.stone.pipeline) {
        rebind(r.shore.stone, {slot(9, texture(crest, gpu.nearest))});
    }
    if (r.shore.contact.pipeline) {
        rebind(r.shore.contact,
               {slot(3, texture(depth, gpu.nearest)), slot(9, texture(crest, gpu.nearest))});
    }
    if (r.villages.shade.pipeline) {
        rebind(r.villages.shade, {slot(1, texture(depth, gpu.nearest))});
        r.villages.receivers.fill(depth.view);
    }
    rebind(r.display, {slot(1, texture(hdr, gpu.linear)), slot(2, output(final))});
    rebind(r.optics.meterPass(), {slot(0, texture(hdr, gpu.linear))});
    rebind(r.glareWidePass, {slot(2, texture(hdr, gpu.linear))});
    for (int i = 0; i < 2; i++) {
        auto &pictures = different ? recording : r.recording;
        rebind(r.footage[i],
               {slot(0, texture(history[i], gpu.linear)), slot(1, output(pictures[i])),
                slot(2, texture(pictures[i ^ 1], gpu.linear)), slot(6, output(final))});
        rebind(r.playback[i], {slot(0, texture(pictures[i], gpu.linear)), slot(1, output(final))});
        rebind(r.glareExtract[i], {slot(0, texture(history[i], gpu.linear))});
        rebind(r.sensorHistory[i],
               {slot(0, texture(hdr, gpu.linear)), slot(1, texture(history[i ^ 1], gpu.linear)),
                slot(2, output(history[i]))});
        rebind(r.optics.resolved[i],
               {slot(0, texture(hdr, gpu.linear)), slot(1, texture(history[i ^ 1], gpu.linear)),
                slot(2, output(history[i]))});
        rebind(r.optics.pass[i],
               {slot(0, texture(hdr, gpu.linear)), slot(1, texture(history[i ^ 1], gpu.linear)),
                slot(2, output(history[i])), slot(3, output(final))});
    }
    r.predicting = false;
    swapImage(r.depth, depth);
    swapImage(r.crestZ, crest);
    swapImage(r.hdr, hdr);
    swapImage(r.final, final);
    for (int i = 0; i < 2; i++) {
        swapImage(r.optics.history[i], history[i]);
        if (different) {
            swapImage(r.recording[i], recording[i]);
        }
    }
    r.optics.reset();
}
} // namespace fly
