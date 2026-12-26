#include "host.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

// The Vulkan layer and hardware still see the real limits. Only this test
// executable's queries see a deliberately reduced capability.
namespace {
enum class Missing {
    width,
    threads,
    textures,
    writable,
    depth,
    land,
    light,
    rotor,
    shadow,
    discrete
};
Missing fault;
} // namespace

extern "C" void __real_vkGetPhysicalDeviceProperties(VkPhysicalDevice,
                                                     VkPhysicalDeviceProperties *);

extern "C" void __wrap_vkGetPhysicalDeviceProperties(VkPhysicalDevice gpu,
                                                     VkPhysicalDeviceProperties *out) {
    __real_vkGetPhysicalDeviceProperties(gpu, out);
    auto &limits = out->limits;
    if (fault == Missing::width) {
        limits.maxComputeWorkGroupSize[0] = 64;
    }
    if (fault == Missing::threads) {
        limits.maxComputeWorkGroupInvocations = 128;
    }
    if (fault == Missing::textures ||
        (fault == Missing::discrete && out->deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)) {
        limits.maxPerStageDescriptorSamplers = 16;
    }
    if (fault == Missing::writable) {
        limits.maxPerStageDescriptorStorageImages = 4;
    }
}

extern "C" void __real_vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice, VkFormat,
                                                           VkFormatProperties *);

extern "C" void __wrap_vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice gpu, VkFormat format,
                                                           VkFormatProperties *out) {
    __real_vkGetPhysicalDeviceFormatProperties(gpu, format, out);
    if (fault == Missing::depth && format == VK_FORMAT_D32_SFLOAT) {
        out->optimalTilingFeatures &= ~VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    }
    if (fault == Missing::shadow && format == VK_FORMAT_R32_SFLOAT) {
        out->optimalTilingFeatures &= ~VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
    }
    if ((fault == Missing::land && format == VK_FORMAT_R16_UNORM) ||
        (fault == Missing::light && format == VK_FORMAT_R32G32B32A32_SFLOAT) ||
        (fault == Missing::rotor && format == VK_FORMAT_R16G16B16A16_SNORM)) {
        out->optimalTilingFeatures &= ~VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    }
}

int main() try {
    if (!std::getenv("FLY_ISOLATED_DISPLAY")) {
        throw std::runtime_error("Run this trial through research/host/isolated");
    }
    auto expect = [](Missing feature, std::string_view text) {
        fault = feature;
        try {
            fly::Host host;
            host.open("Device capability test", 320, 180);
        } catch (const std::runtime_error &error) {
            if (std::string_view(error.what()).find(text) == std::string_view::npos) {
                throw;
            }
            return;
        }
        throw std::runtime_error("Unsupported device accepted");
    };
    expect(Missing::width, "128-wide");
    expect(Missing::threads, "256-invocation");
    expect(Missing::textures, "combined image samplers");
    expect(Missing::writable, "storage images");
    expect(Missing::depth, "D32");
    expect(Missing::land, "R16 UNORM");
    expect(Missing::light, "RGBA32 float");
    expect(Missing::rotor, "RGBA16 SNORM");
    expect(Missing::shadow, "R32 float");
    fault = Missing::textures;
    {
        fly::Gpu headless;
        headless.open();
    }
    puts("Nine unsupported window configurations rejected, headless path retained");
    fault = Missing::discrete;
    try {
        fly::Host host;
        host.open("Device fallback test", 320, 180);
        if (host.gpu.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            throw std::runtime_error("Unsuitable discrete device selected");
        }
        printf("Alternate renderer · %s\n", host.gpu.properties.deviceName);
    } catch (const std::runtime_error &error) {
        if (std::string_view(error.what()).find("combined image samplers") ==
            std::string_view::npos) {
            throw;
        }
        puts("No alternate device available");
    }
} catch (const std::exception &error) {

    fprintf(stderr, "%s\n", error.what());
    return 2;
}
