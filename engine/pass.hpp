#pragma once
#include "gpu.hpp"
#include <initializer_list>

namespace fly {
constexpr uint32_t framesInFlight = 2;

struct Binding {
    VkDescriptorType type;
    VkDescriptorImageInfo image{};
    VkDescriptorBufferInfo buffer{};
    VkDeviceSize stride{};
    uint32_t slot = UINT32_MAX;
};

// Bind optional features at stable shader slots regardless of earlier omissions.
inline Binding slot(uint32_t number, Binding b) {
    b.slot = number;
    return b;
}

inline Binding texture(const Image &image, VkSampler sampler) {
    return {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, {sampler, image.view, sampled.layout}};
}

inline Binding output(const Image &image) {
    return {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, {VK_NULL_HANDLE, image.view, storeOnly.layout}};
}

struct Mip {
    VkDevice device{};
    VkImageView view{};
    Mip() = default;
    Mip(const Mip &) = delete;
    Mip &operator=(const Mip &) = delete;

    ~Mip() {
        if (device) {
            vkDestroyImageView(device, view, nullptr);
        }
    }

    Binding target(const Image &image, uint32_t level) {
        device = image.device;
        VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image = image.handle;
        info.viewType =
            image.range.layerCount > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        info.format = image.format;
        info.subresourceRange = {image.range.aspectMask, level, 1, 0, image.range.layerCount};
        VK_TRY(vkCreateImageView(device, &info, nullptr, &view));
        return {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, {VK_NULL_HANDLE, view, storeOnly.layout}};
    }
};

inline Binding storage(const Buffer &b, VkDeviceSize stride = 0) {
    return {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, {}, {b.handle, 0, stride ? stride : b.size}, stride};
}

inline Binding uniform(const Buffer &b, VkDeviceSize stride) {
    return {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, {}, {b.handle, 0, stride}, stride};
}

constexpr Use depthWrite{
    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT};

struct Raster {
    VkFormat color = VK_FORMAT_UNDEFINED;
    VkFormat depth = VK_FORMAT_D32_SFLOAT;
    VkCullModeFlags cull = VK_CULL_MODE_BACK_BIT;
    bool writeDepth = true;
    bool blend = false;
    // Analytic coverage replaces temporal reconstruction on these pixels.
    bool prefiltered = false;
    VkCompareOp depthCompare = VK_COMPARE_OP_GREATER_OR_EQUAL;
    // Keep source-over coverage in alpha for a background shaded later.
    bool accumulateCoverage = false;
    bool additive = false;
    // The second output supplies coverage, the first keeps axial depth.
    bool dualSource = false;
};

void beginDrawing(VkCommandBuffer cmd, Image *color, Image *depth, bool clearDepth,
                  VkExtent2D extent = {}, bool clearColor = false);

struct Pass {
    VkDevice device{};
    VkDescriptorPool pool{};
    VkDescriptorSetLayout schema{};
    VkDescriptorSet sets[framesInFlight]{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkPipelineBindPoint kind{};
    VkShaderStageFlags stages{};
    uint32_t pushSize{};
    Pass() = default;
    Pass(const Pass &) = delete;
    Pass &operator=(const Pass &) = delete;
    ~Pass();
    void compute(const Gpu &gpu, const char *file, std::initializer_list<Binding> inputs,
                 uint32_t constants = 0);
    void graphics(const Gpu &gpu, const char *vert, const char *frag, Raster raster,
                  std::initializer_list<Binding> inputs, uint32_t constants = 0);
    void bind(VkCommandBuffer cmd, uint32_t frame, const void *data = nullptr) const;

  private:
    void prepare(const Gpu &gpu, std::initializer_list<Binding> inputs, uint32_t constants);
};
} // namespace fly
