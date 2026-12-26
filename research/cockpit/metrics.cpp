// Optional driver compiler counters on the real graphics pipelines. The
// profiling device and capture flags do not enter the timing executable.
#include "pass.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

using namespace fly;

namespace {
bool enabled = false;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL __real_vkCreateDevice(VkPhysicalDevice,
                                                                const VkDeviceCreateInfo *,
                                                                const VkAllocationCallbacks *,
                                                                VkDevice *);

extern "C" VKAPI_ATTR VkResult VKAPI_CALL __wrap_vkCreateDevice(VkPhysicalDevice adapter,
                                                                const VkDeviceCreateInfo *source,
                                                                const VkAllocationCallbacks *memory,
                                                                VkDevice *out) {
    constexpr auto name = VK_KHR_PIPELINE_EXECUTABLE_PROPERTIES_EXTENSION_NAME;
    uint32_t count = 0;
    VK_TRY(vkEnumerateDeviceExtensionProperties(adapter, nullptr, &count, nullptr));
    std::vector<VkExtensionProperties> ext(count);
    VK_TRY(vkEnumerateDeviceExtensionProperties(adapter, nullptr, &count, ext.data()));
    if (std::none_of(ext.begin(), ext.end(),
                     [&](const auto &v) { return !std::strcmp(v.extensionName, name); })) {
        return __real_vkCreateDevice(adapter, source, memory, out);
    }
    VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR query{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 caps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &query};
    vkGetPhysicalDeviceFeatures2(adapter, &caps);
    if (!query.pipelineExecutableInfo) {
        return __real_vkCreateDevice(adapter, source, memory, out);
    }
    auto info = *source;
    std::vector<const char *> names;
    for (uint32_t i = 0; i < info.enabledExtensionCount; ++i) {
        names.push_back(info.ppEnabledExtensionNames[i]);
    }
    names.push_back(name);
    info.enabledExtensionCount = names.size();
    info.ppEnabledExtensionNames = names.data();
    query.pNext = const_cast<void *>(info.pNext);
    info.pNext = &query;
    enabled = true;
    return __real_vkCreateDevice(adapter, &info, memory, out);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL __real_vkCreateGraphicsPipelines(
    VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo *,
    const VkAllocationCallbacks *, VkPipeline *);

extern "C" VKAPI_ATTR VkResult VKAPI_CALL
__wrap_vkCreateGraphicsPipelines(VkDevice device, VkPipelineCache cache, uint32_t count,
                                 const VkGraphicsPipelineCreateInfo *source,
                                 const VkAllocationCallbacks *memory, VkPipeline *out) {
    std::vector<VkGraphicsPipelineCreateInfo> cfg(source, source + count);
    for (auto &c : cfg) {
        c.flags |= VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR;
    }
    return __real_vkCreateGraphicsPipelines(device, cache, count, cfg.data(), memory, out);
}

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    if (!enabled) {
        puts("Pipeline compiler statistics unavailable");
        return 0;
    }
    auto list = reinterpret_cast<PFN_vkGetPipelineExecutablePropertiesKHR>(
        vkGetDeviceProcAddr(gpu.device, "vkGetPipelineExecutablePropertiesKHR"));
    auto get = reinterpret_cast<PFN_vkGetPipelineExecutableStatisticsKHR>(
        vkGetDeviceProcAddr(gpu.device, "vkGetPipelineExecutableStatisticsKHR"));
    if (!list || !get) {
        throw std::runtime_error("Missing statistics interface");
    }
    Buffer buffer;
    buffer.create(gpu, 4096,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    Image image;
    image.create(gpu, {8, 8}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT);
    auto tex = texture(image, gpu.linear);
    puts("variant,stage,subgroup,counter,value");
    for (int trial = 0; trial < argc; ++trial) {
        std::string name = trial ? argv[trial] : "production";
        std::string vert = (name.starts_with("stage") || name == "vcloud")
                               ? "cockpit-" + name + ".vert"
                           : name == "legacy" ? "wyvern.vert"
                                              : "panel.vert";
        std::string frag = trial ? "cockpit-" + name + ".frag" : "panel.frag";
        Pass pass;
        pass.graphics(gpu, vert.c_str(), frag.c_str(), Raster{VK_FORMAT_R16G16B16A16_SFLOAT},
                      {uniform(buffer, 1024), storage(buffer), tex, tex, tex, tex, tex, tex, tex,
                       tex, slot(10, tex), slot(11, tex), slot(12, uniform(buffer, 1024)),
                       slot(13, tex), slot(14, tex)},
                      128);
        uint32_t n = 0;
        VkPipelineInfoKHR info{VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, nullptr, pass.pipeline};
        VK_TRY(list(gpu.device, &info, &n, nullptr));
        std::vector<VkPipelineExecutablePropertiesKHR> props(
            n, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR});
        VK_TRY(list(gpu.device, &info, &n, props.data()));
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t count = 0;
            VkPipelineExecutableInfoKHR exec{VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR,
                                             nullptr, pass.pipeline, i};
            VK_TRY(get(gpu.device, &exec, &count, nullptr));
            std::vector<VkPipelineExecutableStatisticKHR> stats(
                count, {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR});
            VK_TRY(get(gpu.device, &exec, &count, stats.data()));
            for (auto &v : stats) {
                printf("%s,%s,%u,%s,", name.c_str(), props[i].name, props[i].subgroupSize, v.name);
                switch (v.format) {
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_BOOL32_KHR:
                    printf("%u\n", v.value.b32);
                    break;
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_INT64_KHR:
                    printf("%lld\n", (long long)v.value.i64);
                    break;
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_UINT64_KHR:
                    printf("%llu\n", (unsigned long long)v.value.u64);
                    break;
                case VK_PIPELINE_EXECUTABLE_STATISTIC_FORMAT_FLOAT64_KHR:
                    printf("%.10g\n", v.value.f64);
                    break;
                default:
                    throw std::runtime_error("Unexpected statistic type");
                }
            }
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
