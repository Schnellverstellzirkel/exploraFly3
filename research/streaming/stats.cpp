// Device-specific compiler statistics without dispatch, descriptors or scene
// images. The normal renderer and its timing runs never enable this feature.
#include "gpu.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
struct Profiler {
    VkDevice device{};
    PFN_vkGetPipelineExecutablePropertiesKHR list{};
    PFN_vkGetPipelineExecutableStatisticsKHR statistics{};

    ~Profiler() {
        if (device) {
            vkDestroyDevice(device, nullptr);
        }
    }

    bool create(const Gpu &gpu) {
        auto extension = VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME;
        uint32_t count = 0;
        VK_TRY(vkEnumerateDeviceExtensionProperties(gpu.physical, nullptr, &count, nullptr));
        std::vector<VkExtensionProperties> extensions(count);
        VK_TRY(
            vkEnumerateDeviceExtensionProperties(gpu.physical, nullptr, &count, extensions.data()));
        if (std::none_of(extensions.begin(), extensions.end(),
                         [&](const auto &e) { return !strcmp(e.extensionName, extension); })) {
            return false;
        }
        VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR feature{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR};
        VkPhysicalDeviceFeatures2 available{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &feature};
        vkGetPhysicalDeviceFeatures2(gpu.physical, &available);
        if (!feature.pipelineExecutableInfo) {
            return false;
        }
        float priority = 1.f;
        VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue.queueCount = 1;
        queue.pQueuePriorities = &priority;
        queue.queueFamilyIndex = gpu.family;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &feature};
        dc.enabledExtensionCount = 1;
        dc.ppEnabledExtensionNames = &extension;
        dc.queueCreateInfoCount = 1;
        dc.pQueueCreateInfos = &queue;
        VK_TRY(vkCreateDevice(gpu.physical, &dc, nullptr, &device));
        list = reinterpret_cast<PFN_vkGetPipelineExecutablePropertiesKHR>(
            vkGetDeviceProcAddr(device, "vkGetPipelineExecutablePropertiesKHR"));
        statistics = reinterpret_cast<PFN_vkGetPipelineExecutableStatisticsKHR>(
            vkGetDeviceProcAddr(device, "vkGetPipelineExecutableStatisticsKHR"));
        return list && statistics;
    }

    void report(VkPipeline pipeline, const char *path) const {
        uint32_t count = 0;
        VkPipelineInfoKHR info{VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, nullptr, pipeline};
        VK_TRY(list(device, &info, &count, nullptr));
        std::vector<VkPipelineExecutablePropertiesKHR> props(
            count, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR});
        VK_TRY(list(device, &info, &count, props.data()));
        for (uint32_t i = 0; i < count; i++) {
            printf("%s [%s, subgroup %u]", path, props[i].name, props[i].subgroupSize);
            VkPipelineExecutableInfoKHR executable{VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR,
                                                   nullptr, pipeline, i};
            uint32_t n = 0;
            VK_TRY(statistics(device, &executable, &n, nullptr));
            std::vector<VkPipelineExecutableStatisticKHR> stats(
                n, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR});
            VK_TRY(statistics(device, &executable, &n, stats.data()));
            for (const auto &s : stats) {
                printf(" · %s ", s.name);
                switch (s.format) {
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_BOOL32_KHR:
                    printf("%u", s.value.b32);
                    break;
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_INT64_KHR:
                    printf("%lld", (long long)s.value.i64);
                    break;
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_UINT64_KHR:
                    printf("%llu", (unsigned long long)s.value.u64);
                    break;
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_FLOAT64_KHR:
                    printf("%g", s.value.f64);
                    break;
                default:
                    throw std::runtime_error("Unknown executable statistic");
                }
            }
            puts("");
        }
    }
};

struct Trial {
    VkDevice device{};
    VkShaderModule module{};
    VkDescriptorSetLayout schema{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};

    ~Trial() {
        vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, layout, nullptr);
        vkDestroyDescriptorSetLayout(device, schema, nullptr);
        vkDestroyShaderModule(device, module, nullptr);
    }

    void compile(const char *path, const char *bindings, uint32_t bytes) {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        auto n = in.tellg();
        if (n < 20 || n % 4) {
            throw std::runtime_error("Invalid module size");
        }
        std::vector<uint32_t> code(size_t(n) / 4);
        in.seekg(0);
        if (!in.read(reinterpret_cast<char *>(code.data()), n)) {
            throw std::runtime_error("Missing module data");
        }
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.pCode = code.data();
        sm.codeSize = n;
        VK_TRY(vkCreateShaderModule(device, &sm, nullptr, &module));
        std::vector<VkDescriptorSetLayoutBinding> inputs;
        for (uint32_t i = 0; bindings[i]; i++) {
            VkDescriptorType type{};
            switch (bindings[i]) {
            case '.':
                continue;
            case 't':
                type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                break;
            case 'i':
                type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                break;
            case 'u':
                type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                break;
            case 'b':
                type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                break;
            default:
                throw std::runtime_error("Unsupported descriptor");
            }
            inputs.push_back({i, type, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        }
        VkDescriptorSetLayoutCreateInfo sc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        sc.bindingCount = uint32_t(inputs.size());
        sc.pBindings = inputs.data();
        VK_TRY(vkCreateDescriptorSetLayout(device, &sc, nullptr, &schema));
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, bytes};
        VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        lc.setLayoutCount = 1;
        lc.pSetLayouts = &schema;
        lc.pushConstantRangeCount = bytes ? 1 : 0;
        lc.pPushConstantRanges = &range;
        VK_TRY(vkCreatePipelineLayout(device, &lc, nullptr, &layout));
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.flags = VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR;
        pc.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                    nullptr,
                    0,
                    VK_SHADER_STAGE_COMPUTE_BIT,
                    module,
                    "main"};
        pc.layout = layout;
        VK_TRY(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &pipeline));
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 4 || (argc - 1) % 3) {
        throw std::runtime_error("Run profile.py with a list of compute modules");
    }
    Gpu gpu;
    gpu.open();
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
    vkGetPhysicalDeviceProperties2(gpu.physical, &info);
    printf("%s · %s · raw version %08x\n", driver.driverName, driver.driverInfo,
           info.properties.driverVersion);
    Profiler profile;
    if (!profile.create(gpu)) {
        puts("VK_KHR_pipeline_executable_properties unavailable");
        return 0;
    }
    for (int i = 1; i < argc; i += 3) {
        Trial trial{profile.device};
        trial.compile(argv[i], argv[i + 1], std::stoul(argv[i + 2]));
        profile.report(trial.pipeline, argv[i]);
    }
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
