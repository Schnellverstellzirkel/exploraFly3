#pragma once
#include "shadow.hpp"
#include <string>
#include <stdexcept>

namespace streaming {
using namespace fly;

struct Mode {
    const char *name;
    int format;
    bool wave;
    const char *overrideFile{};

    VkFormat pixels() const {
        return format >= 2   ? VK_FORMAT_R32_SFLOAT
               : format == 1 ? VK_FORMAT_R8G8B8A8_UNORM
                             : VK_FORMAT_R16G16B16A16_SFLOAT;
    }

    const char *file() const {
        if (overrideFile) {
            return overrideFile;
        }
        if (format < 0) {
            return "stock.comp";
        }
        if (format >= 5) {
            return wave ? "ocean.comp" : "oceanShared.comp";
        }
        static constexpr const char *waves[]{"wave0.comp", "wave1.comp", "wave2.comp", "wave3.comp",
                                             "wave4.comp"};
        static constexpr const char *scans[]{"scan0.comp", "scan1.comp", "scan2.comp", "scan3.comp",
                                             "scan4.comp"};
        return wave ? waves[format] : scans[format];
    }

    std::string consumer(const char *type) const {
        return type + std::to_string(std::max(0, format)) + ".comp";
    }
};

constexpr Mode stock{"stock", -1, false};
constexpr Mode portable{"portable", 0, false};
constexpr Mode subgroup{"subgroup", 0, true};
constexpr Mode normal{"normal", 1, true};
constexpr Mode compact{"compact", 2, true};
constexpr Mode fast{"fast", 3, true};
constexpr Mode fallback{"fallback", 3, false};
constexpr Mode geometric{"geometric", 4, true};
constexpr Mode portableGeom{"geomFallback", 4, false};
constexpr Mode k1{"waveK1", 4, true, "waveK1.comp"};
constexpr Mode ocean{"ocean", 5, true};
constexpr Mode tilt{"tilt", 6, true};
constexpr Mode oceanShared{"oceanShared", 5, false};
constexpr Mode shared1{"sharedK1", 5, false, "sharedK1.comp"};
constexpr Mode k2{"waveK2", 4, true, "waveK2.comp"};
constexpr Mode k8{"waveK8", 4, true, "waveK8.comp"};
constexpr Mode shared2{"sharedK2", 4, false, "sharedK2.comp"};
constexpr Mode proposed{"proposed", 7, false, "proposed.comp"};
constexpr Mode modes[]{stock,    portable,  subgroup,     normal,      compact, fast,
                       fallback, geometric, portableGeom, k1,          k2,      k8,
                       shared2,  ocean,     tilt,         oceanShared, shared1, proposed};

inline bool waves(const Gpu &gpu) {
    VkPhysicalDeviceSubgroupProperties p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &p};
    vkGetPhysicalDeviceProperties2(gpu.physical, &props);
    constexpr VkSubgroupFeatureFlags required =
        VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_ARITHMETIC_BIT |
        VK_SUBGROUP_FEATURE_BALLOT_BIT | VK_SUBGROUP_FEATURE_SHUFFLE_BIT;
    return (p.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) &&
           (p.supportedOperations & required) == required;
}

inline bool supports(const Gpu &gpu, VkFormat format) {
    VkFormatProperties p{};
    vkGetPhysicalDeviceFormatProperties(gpu.physical, format, &p);
    constexpr VkFormatFeatureFlags needed =
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
        VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    return (p.optimalTilingFeatures & needed) == needed;
}

inline constexpr VkImageUsageFlags use =
    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

struct Atlas {
    Image field;
    Pass pass;

    void create(const Gpu &gpu, const Image &heights, Mode mode, bool clearable = false) {
        if ((mode.wave && !waves(gpu)) || !supports(gpu, mode.pixels())) {
            throw std::runtime_error(std::string("Unsupported shadow mode ") + mode.name);
        }
        field.create(gpu, heights.extent, mode.pixels(),
                     use | (clearable ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0));
        pass.compute(gpu, mode.file(), {texture(heights, gpu.linear), output(field)},
                     sizeof(Sweep));
    }

    void dispatch(VkCommandBuffer cmd, Sweep sweep) {
        int n = sweep.lineCount(field.extent);
        field.transition(cmd, storeOnly);
        pass.bind(cmd, 0, &sweep);
        vkCmdDispatch(cmd, n, 1, 1);
        field.transition(cmd, sampled);
    }
};
} // namespace streaming
