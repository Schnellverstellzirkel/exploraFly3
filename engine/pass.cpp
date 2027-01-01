#include "pass.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>
#include <cstdio>

namespace fly {
namespace {
struct Module {
    VkDevice device;
    VkShaderModule handle{};

    Module(VkDevice d, const char *file) : device(d) {
        char exe[4096];
        auto len = readlink("/proc/self/exe", exe, sizeof exe);
        if (len <= 0 || size_t(len) >= sizeof exe) {
            throw std::runtime_error("Can't locate shaders");
        }
        exe[len] = 0;
        std::string path = std::string(exe, strrchr(exe, '/') + 1) + "shaders/" + file + ".spv";
        FILE *f = fopen(path.c_str(), "rb");
        if (!f) {
            throw std::runtime_error("Missing shader " + path);
        }
        fseek(f, 0, SEEK_END);
        auto n = ftell(f);
        rewind(f);
        if (n < 20 || n % 4) {
            fclose(f);
            throw std::runtime_error("Invalid shader " + path);
        }
        std::vector<uint32_t> data(n / 4);
        auto got = fread(data.data(), 4, data.size(), f);
        fclose(f);
        if (got != data.size()) {
            throw std::runtime_error("Truncated shader " + path);
        }
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = n;
        ci.pCode = data.data();
        VK_TRY(vkCreateShaderModule(device, &ci, nullptr, &handle));
    }

    ~Module() { vkDestroyShaderModule(device, handle, nullptr); }
};
} // namespace

Pass::~Pass() {
    if (!device) {
        return;
    }
    vkDestroyPipeline(device, pipeline, nullptr);
    vkDestroyPipelineLayout(device, layout, nullptr);
    vkDestroyDescriptorPool(device, pool, nullptr);
    vkDestroyDescriptorSetLayout(device, schema, nullptr);
}

void Pass::prepare(const Gpu &gpu, std::initializer_list<Binding> inputs, uint32_t constants) {
    device = gpu.device;
    pushSize = constants;
    constexpr uint32_t limit = 48;
    if (inputs.size() > limit) {
        throw std::runtime_error("Too many shader inputs");
    }
    VkDescriptorSetLayoutBinding bindings[limit]{};
    uint32_t textures = 0, images = 0, uniforms = 0, storageBuffers = 0;
    uint32_t n = 0;
    for (auto &spec : inputs) {
        switch (spec.type) {
        case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
            ++textures;
            break;
        case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
            ++images;
            break;
        case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            ++uniforms;
            break;
        case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
            ++storageBuffers;
            break;
        default:
            throw std::runtime_error("Unsupported shader descriptor type");
        }
        bindings[n] = {spec.slot == UINT32_MAX ? n : spec.slot, spec.type, 1, stages, nullptr};
        ++n;
    }
    // One descriptor set is visible to each stage. The pool alone holds both
    // frame slots. A combined image sampler consumes both kinds of capacity.
    const auto &limits = gpu.properties.limits;
    auto check = [](const char *name, uint32_t used, uint32_t available) {
        if (used > available) {
            throw std::runtime_error("Vulkan pass requires " + std::to_string(used) + " " + name +
                                     ", device limit is " + std::to_string(available));
        }
    };
    check("combined image samplers", textures,
          std::min({limits.maxPerStageDescriptorSamplers, limits.maxDescriptorSetSamplers,
                    limits.maxPerStageDescriptorSampledImages, limits.maxDescriptorSetSampledImages}));
    check("storage images", images, std::min(limits.maxPerStageDescriptorStorageImages,
                                            limits.maxDescriptorSetStorageImages));
    check("uniform buffers", uniforms, std::min(limits.maxPerStageDescriptorUniformBuffers,
                                               limits.maxDescriptorSetUniformBuffers));
    check("storage buffers", storageBuffers, std::min(limits.maxPerStageDescriptorStorageBuffers,
                                                     limits.maxDescriptorSetStorageBuffers));
    check("push constant bytes", pushSize, limits.maxPushConstantsSize);
    VkDescriptorPoolSize counts[4];
    uint32_t types = 0;
    auto reserve = [&](VkDescriptorType type, uint32_t count) {
        if (count) {
            counts[types++] = {type, count * framesInFlight};
        }
    };
    reserve(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, textures);
    reserve(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, images);
    reserve(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, uniforms);
    reserve(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, storageBuffers);
    VkDescriptorSetLayoutCreateInfo sc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sc.bindingCount = n;
    sc.pBindings = bindings;
    VK_TRY(vkCreateDescriptorSetLayout(device, &sc, nullptr, &schema));
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pc.poolSizeCount = types;
    pc.pPoolSizes = counts;
    pc.maxSets = framesInFlight;
    VK_TRY(vkCreateDescriptorPool(device, &pc, nullptr, &pool));
    for (uint32_t frame = 0; frame < framesInFlight; frame++) {
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &schema;
        VK_TRY(vkAllocateDescriptorSets(device, &alloc, &sets[frame]));
        VkWriteDescriptorSet writes[limit]{};
        VkDescriptorBufferInfo buffers[limit]{};
        uint32_t i = 0;
        for (auto &spec : inputs) {
            buffers[i] = spec.buffer;
            buffers[i].offset = spec.stride * frame;
            auto &w = writes[i];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = sets[frame];
            w.dstBinding = bindings[i].binding;
            w.descriptorCount = 1;
            w.descriptorType = spec.type;
            w.pImageInfo = &spec.image;
            w.pBufferInfo = &buffers[i];
            ++i;
        }
        vkUpdateDescriptorSets(device, n, writes, 0, nullptr);
    }
    VkPushConstantRange range{stages, 0, pushSize};
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    lc.setLayoutCount = 1;
    lc.pSetLayouts = &schema;
    lc.pushConstantRangeCount = pushSize ? 1 : 0;
    lc.pPushConstantRanges = &range;
    VK_TRY(vkCreatePipelineLayout(device, &lc, nullptr, &layout));
}

void Pass::compute(const Gpu &gpu, const char *file, std::initializer_list<Binding> inputs,
                   uint32_t constants) {
    kind = VK_PIPELINE_BIND_POINT_COMPUTE;
    stages = VK_SHADER_STAGE_COMPUTE_BIT;
    prepare(gpu, inputs, constants);
    Module shader(device, file);
    VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pc.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pc.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pc.stage.module = shader.handle;
    pc.stage.pName = "main";
    pc.layout = layout;
    VK_TRY(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &pipeline));
}

void Pass::bind(VkCommandBuffer cmd, uint32_t frame, const void *data) const {
    vkCmdBindPipeline(cmd, kind, pipeline);
    vkCmdBindDescriptorSets(cmd, kind, layout, 0, 1, &sets[frame], 0, nullptr);
    if (pushSize) {
        vkCmdPushConstants(cmd, layout, stages, 0, pushSize, data);
    }
}
} // namespace fly

#include <optional>

namespace fly {
void Pass::graphics(const Gpu &gpu, const char *vert, const char *frag, Raster raster,
                    std::initializer_list<Binding> inputs, uint32_t constants) {
    kind = VK_PIPELINE_BIND_POINT_GRAPHICS;
    stages = VK_SHADER_STAGE_VERTEX_BIT | (frag ? VK_SHADER_STAGE_FRAGMENT_BIT : 0);
    prepare(gpu, inputs, constants);
    Module vs(device, vert);
    std::optional<Module> fs;
    if (frag) {
        fs.emplace(device, frag);
    }
    VkPipelineShaderStageCreateInfo shaders[2]{};
    for (int i = 0; i < (frag ? 2 : 1); ++i) {
        shaders[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        shaders[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        shaders[i].module = i ? fs->handle : vs.handle;
        shaders[i].pName = "main";
    }
    VkPipelineVertexInputStateCreateInfo vi{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = raster.cull;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = raster.depth != VK_FORMAT_UNDEFINED;
    ds.depthWriteEnable = raster.writeDepth;
    ds.depthCompareOp = raster.depthCompare;
    VkPipelineColorBlendAttachmentState blend{};
    // Ordinary transparency keeps axial depth. Analytically integrated coverage
    // writes zero to request a single centred sample in the temporal resolve.
    blend.colorWriteMask =
        raster.blend && !raster.prefiltered && !raster.accumulateCoverage ? 0x7 : 0xf;
    blend.blendEnable = raster.blend;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.srcAlphaBlendFactor = raster.prefiltered ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor =
        raster.prefiltered ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    if (raster.additive) {
        blend.blendEnable = VK_TRUE;
        blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blend.srcAlphaBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    }
    if (raster.dualSource) {
        // Blend radiance with coverage from the second fragment output
        // and keep the winning surface's axial distance in HDR alpha.
        blend.colorWriteMask = 0xf;
        blend.blendEnable = VK_TRUE;
        blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC1_ALPHA;
        blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    }
    VkPipelineColorBlendStateCreateInfo cb{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = raster.color != VK_FORMAT_UNDEFINED;
    cb.pAttachments = &blend;
    VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = states;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = cb.attachmentCount;
    ri.pColorAttachmentFormats = &raster.color;
    ri.depthAttachmentFormat = raster.depth;
    VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri};
    pc.stageCount = frag ? 2 : 1;
    pc.pStages = shaders;
    pc.pVertexInputState = &vi;
    pc.pInputAssemblyState = &ia;
    pc.pViewportState = &viewport;
    pc.pRasterizationState = &rs;
    pc.pMultisampleState = &ms;
    pc.pDepthStencilState = &ds;
    pc.pColorBlendState = &cb;
    pc.pDynamicState = &dyn;
    pc.layout = layout;
    VK_TRY(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &pipeline));
}

void beginDrawing(VkCommandBuffer cmd, Image *color, Image *depth, bool clearDepth,
                  VkExtent2D size, bool clearColor) {
    if (!size.width) {
        size = (depth ? depth : color)->extent;
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea.extent = size;
    ri.layerCount = 1;
    VkRenderingAttachmentInfo c{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, d = c;
    if (color) {
        Use rw = colorWrite;
        if (!clearColor) {
            rw.access |= VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        }
        color->transition(cmd, rw);
        c.imageView = color->view;
        c.imageLayout = rw.layout;
        c.loadOp = clearColor ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        c.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &c;
    }
    if (depth) {
        depth->transition(cmd, depthWrite);
        d.imageView = depth->view;
        d.imageLayout = depthWrite.layout;
        d.loadOp = clearDepth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ri.pDepthAttachment = &d;
    }
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{0, 0, float(size.width), float(size.height), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &ri.renderArea);
}
} // namespace fly
