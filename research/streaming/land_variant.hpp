#pragma once
#include "pass.hpp"
#include <fstream>
#include <stdexcept>
#include <vector>

namespace fly::study {
// Load another implementation of a compute pass with identical bindings
// and push ranges. The live renderer continues to own the descriptors.
struct LandVariant {
    LandVariant() = default;
    LandVariant(const LandVariant &) = delete;
    LandVariant &operator=(const LandVariant &) = delete;
    VkDevice device{};
    VkPipeline handle{};
    VkShaderModule module{};

    ~LandVariant() {
        if (!device) {
            return;
        }
        vkDestroyPipeline(device, handle, nullptr);
        vkDestroyShaderModule(device, module, nullptr);
    }

    void create(const Gpu &gpu, const Pass &pass, const char *path) {
        device = gpu.device;
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        auto n = in.tellg();
        if (n < 20 || n % 4) {
            throw std::runtime_error("Invalid land module size");
        }
        std::vector<uint32_t> code(size_t(n) / 4);
        in.seekg(0);
        if (!in.read(reinterpret_cast<char *>(code.data()), n)) {
            throw std::runtime_error("Missing land module");
        }
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.pCode = code.data();
        sm.codeSize = n;
        VK_TRY(vkCreateShaderModule(device, &sm, nullptr, &module));
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                    nullptr,
                    0,
                    VK_SHADER_STAGE_COMPUTE_BIT,
                    module,
                    "main"};
        pc.layout = pass.layout;
        VK_TRY(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &handle));
    }
};

} // namespace fly::study
