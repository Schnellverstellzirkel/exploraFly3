#include "gpu.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace fly {
namespace {
bool supports(std::span<const VkExtensionProperties> list, const char *name) {
    return std::any_of(list.begin(), list.end(),
                       [&](const auto &item) { return !strcmp(item.extensionName, name); });
}

bool formatlessStorage(VkPhysicalDevice device, VkFormat format) {
    VkFormatProperties3 props{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
    VkFormatProperties2 info{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &props};
    vkGetPhysicalDeviceFormatProperties2(device, format, &info);
    constexpr auto required = VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT |
                              VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT |
                              VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT;
    return (props.optimalTilingFeatures & required) == required;
}

// Check the flight renderer before preferring a discrete GPU. Standalone
// headless passes only need their own resources and skip these scene limits.
const char *missingFlightFeature(VkPhysicalDevice device, const VkPhysicalDeviceLimits &limits) {
    if (limits.maxComputeWorkGroupInvocations < 256 || limits.maxComputeWorkGroupSize[0] < 128) {
        return "a 128-wide terrain scan and 256-invocation wave filter";
    }
    if (std::min({limits.maxPerStageDescriptorSamplers, limits.maxDescriptorSetSamplers,
                  limits.maxPerStageDescriptorSampledImages,
                  limits.maxDescriptorSetSampledImages}) < 32) {
        return "32 combined image samplers for terrain";
    }
    if (std::min(limits.maxPerStageDescriptorStorageImages, limits.maxDescriptorSetStorageImages) <
        5) {
        return "five storage images for mip generation";
    }
    auto supportsFormat = [&](VkFormat format, VkFormatFeatureFlags required) {
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(device, format, &properties);
        return (properties.optimalTilingFeatures & required) == required;
    };
    if (!supportsFormat(VK_FORMAT_D32_SFLOAT, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                                  VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) {
        return "sampled D32 depth attachments";
    }
    constexpr auto linear = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                            VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if (!supportsFormat(VK_FORMAT_R32_SFLOAT, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT |
                                                  VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                                  VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                                                  VK_FORMAT_FEATURE_TRANSFER_SRC_BIT)) {
        return "sampled R32 float terrain shadow storage";
    }
    if (!supportsFormat(VK_FORMAT_R16_UNORM, linear)) {
        return "linear R16 UNORM terrain sampling";
    }
    if (!supportsFormat(VK_FORMAT_R32G32B32A32_SFLOAT, linear)) {
        return "linear RGBA32 float atmospheric sampling";
    }
    if (!supportsFormat(VK_FORMAT_R16G16B16A16_SNORM, linear)) {
        return "linear RGBA16 SNORM rotor sampling";
    }
    return nullptr;
}
} // namespace

VkFormat surfaceFormat(VkPhysicalDevice physical, VkSurfaceKHR surface) {
    uint32_t count = 0;
    VK_TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, nullptr));
    std::vector<VkSurfaceFormatKHR> formats(count);
    VK_TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats.data()));
    // The final compute pass has already applied the display transfer function.
    // UNORM avoids a second encoding on blits. RGBA allows a direct native-size copy.
    for (auto fmt : {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM}) {
        for (auto &entry : formats) {
            if (entry.format != fmt || entry.colorSpace != VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                continue;
            }
            VkFormatProperties props;
            vkGetPhysicalDeviceFormatProperties(physical, fmt, &props);
            if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) {
                return fmt;
            }
        }
    }
    return VK_FORMAT_UNDEFINED;
}

void checkVk(VkResult result, const char *call) {
    if (result == VK_SUCCESS) {
        return;
    }
    char message[512];
    snprintf(message, sizeof message, "%s failed (VkResult %d)", call, result);
    throw std::runtime_error(message);
}

Gpu::~Gpu() {
    if (device) {
        vkDeviceWaitIdle(device);
        for (auto s : {linear, repeat, nearest, repeatNearest}) {
            vkDestroySampler(device, s, nullptr);
        }
        vkDestroyCommandPool(device, pool, nullptr);
        vkDestroyDevice(device, nullptr);
    }
    if (instance) {
        vkDestroyInstance(instance, nullptr);
    }
}

void Gpu::open() {
    createInstance({});
    createDevice(VK_NULL_HANDLE);
}

void Gpu::createInstance(std::span<const char *const> extensions) {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "exploraFly3";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    std::vector<const char *> names(extensions.begin(), extensions.end());
    if (!names.empty()) {
        uint32_t count = 0;
        VK_TRY(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr));
        std::vector<VkExtensionProperties> available(count);
        VK_TRY(vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data()));
        constexpr auto capabilities = VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME;
        constexpr auto maintenance = VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME;
        if (supports(available, capabilities) && supports(available, maintenance)) {
            names.push_back(capabilities);
            names.push_back(maintenance);
            surfaceMaintenance = true;
        }
    }
    ci.enabledExtensionCount = uint32_t(names.size());
    ci.ppEnabledExtensionNames = names.data();
    VK_TRY(vkCreateInstance(&ci, nullptr, &instance));
}

void Gpu::createDevice(VkSurfaceKHR surface) {
    uint32_t n = 0;
    VK_TRY(vkEnumeratePhysicalDevices(instance, &n, nullptr));
    std::vector<VkPhysicalDevice> devices(n);
    VK_TRY(vkEnumeratePhysicalDevices(instance, &n, devices.data()));
    const char *filter = getenv("FLY_GPU");
    const char *missing = nullptr;
    int best = -1;
    std::vector<VkExtensionProperties> extensions;
    for (auto d : devices) {
        VkPhysicalDeviceProperties caps;
        vkGetPhysicalDeviceProperties(d, &caps);
        if (caps.apiVersion < VK_API_VERSION_1_3 || (filter && !strstr(caps.deviceName, filter))) {
            continue;
        }
        VkPhysicalDeviceVulkan13Features features{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &features};
        vkGetPhysicalDeviceFeatures2(d, &all);
        if (!features.dynamicRendering || !features.synchronization2 ||
            !all.features.shaderClipDistance) {
            continue;
        }
        int score = caps.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
                    : caps.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                : 1;
        if (score <= best) {
            continue;
        }
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(d, &count, nullptr);
        std::vector<VkQueueFamilyProperties> qs(count);
        vkGetPhysicalDeviceQueueFamilyProperties(d, &count, qs.data());
        constexpr auto required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        uint32_t render = UINT32_MAX, present = UINT32_MAX;
        for (uint32_t i = 0; i < count; ++i) {
            bool draws = (qs[i].queueFlags & required) == required;
            VkBool32 displays = VK_TRUE;
            if (surface) {
                VK_TRY(vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &displays));
            }
            if (draws && displays) {
                render = present = i;
                break;
            }
            if (draws && render == UINT32_MAX) {
                render = i;
            }
            if (displays && present == UINT32_MAX) {
                present = i;
            }
        }
        if (render == UINT32_MAX || present == UINT32_MAX) {
            continue;
        }
        if (surface) {
            VK_TRY(vkEnumerateDeviceExtensionProperties(d, nullptr, &count, nullptr));
            std::vector<VkExtensionProperties> available(count);
            VK_TRY(vkEnumerateDeviceExtensionProperties(d, nullptr, &count, available.data()));
            if (!supports(available, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
                continue;
            }
            VkSurfaceCapabilitiesKHR screen;
            VK_TRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(d, surface, &screen));
            auto format = surfaceFormat(d, surface);
            if (!(screen.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) ||
                format == VK_FORMAT_UNDEFINED) {
                continue;
            }
            if (auto reason = missingFlightFeature(d, caps.limits)) {
                missing = reason;
                continue;
            }
            // The same shader must handle both the BGRA swapchain and RGBA
            // captures. A later overlay can also read the current display image.
            nativeBgra = format == VK_FORMAT_B8G8R8A8_UNORM &&
                         (screen.supportedUsageFlags & VK_IMAGE_USAGE_STORAGE_BIT) &&
                         all.features.shaderStorageImageReadWithoutFormat &&
                         all.features.shaderStorageImageWriteWithoutFormat &&
                         formatlessStorage(d, format) &&
                         formatlessStorage(d, VK_FORMAT_R8G8B8A8_UNORM);
            extensions.swap(available);
        }
        physical = d;
        properties = caps;
        family = render;
        presentFamily = present;
        timerBits = qs[render].timestampValidBits;
        best = score;
    }
    if (!physical) {
        if (missing) {
            throw std::runtime_error(std::string("Vulkan flight renderer requires ") + missing +
                                     ". Check FLY_GPU.");
        }
        if (surface) {
            throw std::runtime_error(
                "No suitable Vulkan 1.3 device can display an RGBA/BGRA "
                "swapchain on this surface. Check FLY_GPU and SDL_VIDEODRIVER.");
        }
        throw std::runtime_error("No suitable Vulkan 1.3 device with dynamic rendering and "
                                 "synchronization2. Check FLY_GPU.");
    }
    float priority = 1;
    VkDeviceQueueCreateInfo queues[2]{{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}};
    queues[0].queueCount = 1;
    queues[0].queueFamilyIndex = family;
    queues[0].pQueuePriorities = &priority;
    queues[1] = queues[0];
    queues[1].queueFamilyIndex = presentFamily;
    VkPhysicalDeviceVulkan13Features features{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    features.synchronization2 = features.dynamicRendering = VK_TRUE;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &features};
    VkPhysicalDeviceFeatures enabled{};
    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceFeatures(physical, &supported);
    multiIndirect = supported.multiDrawIndirect && supported.drawIndirectFirstInstance;
    enabled.multiDrawIndirect = enabled.drawIndirectFirstInstance = multiIndirect;
    dualSource = supported.dualSrcBlend;
    enabled.dualSrcBlend = dualSource;
    enabled.shaderClipDistance = VK_TRUE;
    enabled.shaderStorageImageReadWithoutFormat = nativeBgra;
    enabled.shaderStorageImageWriteWithoutFormat = nativeBgra;
    dc.pEnabledFeatures = &enabled;
    dc.queueCreateInfoCount = family == presentFamily ? 1 : 2;
    dc.pQueueCreateInfos = queues;
    VkPhysicalDeviceSwapchainMaintenance1FeaturesEXT fences{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_EXT};
    VkPhysicalDevicePresentIdFeaturesKHR id{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
    VkPhysicalDevicePresentWaitFeaturesKHR wait{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
    const char *names[4];
    if (surface) {
        constexpr auto maintenance = VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME;
        constexpr auto presentId = VK_KHR_PRESENT_ID_EXTENSION_NAME;
        constexpr auto presentWait = VK_KHR_PRESENT_WAIT_EXTENSION_NAME;
        VkPhysicalDeviceFeatures2 available{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        if (surfaceMaintenance && supports(extensions, maintenance)) {
            available.pNext = &fences;
        }
        if (supports(extensions, presentId) && supports(extensions, presentWait)) {
            wait.pNext = available.pNext;
            id.pNext = &wait;
            available.pNext = &id;
        }
        vkGetPhysicalDeviceFeatures2(physical, &available);
        names[dc.enabledExtensionCount++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        if (fences.swapchainMaintenance1) {
            presentFences = true;
            names[dc.enabledExtensionCount++] = maintenance;
            features.pNext = &fences;
        }
        if (id.presentId && wait.presentWait) {
            names[dc.enabledExtensionCount++] = presentId;
            names[dc.enabledExtensionCount++] = presentWait;
            wait.pNext = features.pNext;
            features.pNext = &id;
        }
        dc.ppEnabledExtensionNames = names;
    }
    VK_TRY(vkCreateDevice(physical, &dc, nullptr, &device));
    vkGetDeviceQueue(device, family, 0, &queue);
    if (surface) {
        vkGetDeviceQueue(device, presentFamily, 0, &presentQueue);
        if (id.presentId && wait.presentWait) {
            waitForPresent = reinterpret_cast<PFN_vkWaitForPresentKHR>(
                vkGetDeviceProcAddr(device, "vkWaitForPresentKHR"));
        }
    }
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pc.queueFamilyIndex = family;
    pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VK_TRY(vkCreateCommandPool(device, &pc, nullptr, &pool));
    auto sampler = [&](VkSampler &s, VkFilter f, VkSamplerAddressMode wrap) {
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter = info.minFilter = f;
        info.addressModeU = info.addressModeV = info.addressModeW = wrap;
        info.mipmapMode =
            f == VK_FILTER_LINEAR ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        info.maxLod = VK_LOD_CLAMP_NONE;
        VK_TRY(vkCreateSampler(device, &info, nullptr, &s));
    };
    sampler(linear, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    sampler(repeat, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    sampler(nearest, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    sampler(repeatNearest, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    fprintf(stderr, "%s · Vulkan %u.%u · %u-bit timestamps\n", properties.deviceName,
            VK_API_VERSION_MAJOR(properties.apiVersion),
            VK_API_VERSION_MINOR(properties.apiVersion), timerBits);
}

uint32_t Gpu::memoryType(uint32_t valid, VkMemoryPropertyFlags needs,
                         VkMemoryPropertyFlags prefer) const {
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(physical, &mem);
    uint32_t fallback = UINT32_MAX;
    for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
        auto flags = mem.memoryTypes[i].propertyFlags;
        if (!(valid & (1u << i)) || (flags & needs) != needs) {
            continue;
        }
        if ((flags & prefer) == prefer) {
            return i;
        }
        if (fallback == UINT32_MAX) {
            fallback = i;
        }
    }
    if (fallback == UINT32_MAX) {
        throw std::runtime_error("No compatible memory type");
    }
    return fallback;
}

VkCommandBuffer Gpu::begin() const {
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = pool;
    alloc.commandBufferCount = 1;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    VkCommandBuffer cmd;
    VK_TRY(vkAllocateCommandBuffers(device, &alloc, &cmd));
    VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd, &info));
    return cmd;
}

// Synchronous startup uploads and tests only.
void Gpu::finish(VkCommandBuffer cmd) const {
    VK_TRY(vkEndCommandBuffer(cmd));
    VkCommandBufferSubmitInfo batch{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    batch.commandBuffer = cmd;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &batch;
    VK_TRY(vkQueueSubmit2(queue, 1, &submit, VK_NULL_HANDLE));
    VK_TRY(vkQueueWaitIdle(queue));
    vkFreeCommandBuffers(device, pool, 1, &cmd);
}

Buffer::~Buffer() {
    if (!device) {
        return;
    }
    if (ptr) {
        vkUnmapMemory(device, memory);
    }
    vkDestroyBuffer(device, handle, nullptr);
    vkFreeMemory(device, memory, nullptr);
}

void Buffer::create(const Gpu &gpu, VkDeviceSize bytes, VkBufferUsageFlags usage, bool host,
                    VkMemoryPropertyFlags preferred) {
    device = gpu.device;
    size = bytes;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes;
    info.usage = usage;
    VK_TRY(vkCreateBuffer(device, &info, nullptr, &handle));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, handle, &req);
    auto required =
        host ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
             : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex =
        gpu.memoryType(req.memoryTypeBits, required, host ? preferred : 0);
    auto result = vkAllocateMemory(device, &alloc, nullptr, &memory);
    if (result == VK_ERROR_OUT_OF_DEVICE_MEMORY && host &&
        preferred == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
        // Small CPU-visible device heaps can fill on discrete adapters.
        auto other = req.memoryTypeBits & ~(1u << alloc.memoryTypeIndex);
        alloc.memoryTypeIndex = gpu.memoryType(other, required, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        result = vkAllocateMemory(device, &alloc, nullptr, &memory);
    }
    VK_TRY(result);
    VK_TRY(vkBindBufferMemory(device, handle, memory, 0));
    if (host) {
        VK_TRY(vkMapMemory(device, memory, 0, bytes, 0, &ptr));
    }
}

void Buffer::upload(const Gpu &gpu, VkBufferUsageFlags usage, const void *src, VkDeviceSize first,
                    const void *second, VkDeviceSize count) {
    if (!src || !first || (count && !second) || count > UINT64_MAX - first) {
        throw std::invalid_argument("Invalid immutable buffer payload");
    }
    create(gpu, first + count, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    Buffer staging;
    staging.create(gpu, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    std::memcpy(staging.ptr, src, first);
    if (count) {
        std::memcpy(static_cast<char *>(staging.ptr) + first, second, count);
    }
    VkBufferCopy region{0, 0, size};
    auto cmd = gpu.begin();
    vkCmdCopyBuffer(cmd, staging.handle, handle, 1, &region);
    VkMemoryBarrier2 ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    ready.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    ready.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    ready.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    ready.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &ready;
    vkCmdPipelineBarrier2(cmd, &dependency);
    gpu.finish(cmd);
}

Image::~Image() {
    if (!device) {
        return;
    }
    vkDestroyImageView(device, view, nullptr);
    vkDestroyImage(device, handle, nullptr);
    vkFreeMemory(device, memory, nullptr);
}

void Image::create(const Gpu &gpu, VkExtent2D size, VkFormat fmt, VkImageUsageFlags usage,
                   uint32_t levels, uint32_t slices, uint32_t layers) {
    device = gpu.device;
    format = fmt;
    extent = size;
    bool depth = fmt == VK_FORMAT_D32_SFLOAT || fmt == VK_FORMAT_D16_UNORM;
    range = {depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers};
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = slices > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = {size.width, size.height, slices};
    ci.mipLevels = levels;
    ci.arrayLayers = layers;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = usage;
    VK_TRY(vkCreateImage(device, &ci, nullptr, &handle));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(device, handle, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = gpu.memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_TRY(vkAllocateMemory(device, &alloc, nullptr, &memory));
    VK_TRY(vkBindImageMemory(device, handle, memory, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = handle;
    vi.format = fmt;
    vi.viewType = slices > 1   ? VK_IMAGE_VIEW_TYPE_3D
                  : layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                               : VK_IMAGE_VIEW_TYPE_2D;
    vi.subresourceRange = range;
    VK_TRY(vkCreateImageView(device, &vi, nullptr, &view));
}

void Image::upload(const Gpu &gpu, VkExtent2D size, VkFormat fmt, const void *bytes,
                   VkDeviceSize count, uint32_t levels, uint32_t layers) {
    if (levels < 1 || levels > 16 || !layers ||
        ((levels > 1 || layers > 1) && fmt != VK_FORMAT_R8G8B8A8_UNORM)) {
        throw std::runtime_error("Bad texture mip format");
    }
    create(gpu, size, fmt, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, levels,
           1, layers);
    Buffer stage;
    stage.create(gpu, count, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    memcpy(stage.ptr, bytes, count);
    auto cmd = gpu.begin();
    transition(cmd, copyTo);
    VkBufferImageCopy copies[16]{};
    VkDeviceSize offset = 0;
    for (uint32_t mip = 0; mip < levels; ++mip) {
        auto w = std::max(1u, size.width >> mip), h = std::max(1u, size.height >> mip);
        copies[mip].bufferOffset = offset;
        copies[mip].imageSubresource = {range.aspectMask, mip, 0, layers};
        copies[mip].imageExtent = {w, h, 1};
        offset += 4ull * w * h * layers;
    }
    if ((levels > 1 || layers > 1) && offset != count) {
        throw std::runtime_error("Invalid mip chain length");
    }
    vkCmdCopyBufferToImage(cmd, stage.handle, handle, copyTo.layout, levels, copies);
    transition(cmd, sampled);
    gpu.finish(cmd);
}

void Image::transition(VkCommandBuffer cmd, Use next) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = use.stage;
    b.srcAccessMask = use.access;
    b.dstStageMask = next.stage;
    b.dstAccessMask = next.access;
    b.oldLayout = use.layout;
    b.newLayout = next.layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = handle;
    b.subresourceRange = range;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
    use = next;
}

void Image::readback(VkCommandBuffer cmd, Buffer &target, uint32_t level) {
    if (level >= range.levelCount) {
        throw std::runtime_error("Invalid readback mip");
    }
    uint32_t w = std::max(1u, extent.width >> level), h = std::max(1u, extent.height >> level);
    unsigned pixelBytes = 0;
    if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        pixelBytes = 8;
    } else if (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM ||
               format == VK_FORMAT_R32_SFLOAT || format == VK_FORMAT_R32_UINT ||
               format == VK_FORMAT_D32_SFLOAT) {
        pixelBytes = 4;
    } else if (format == VK_FORMAT_D16_UNORM) {
        pixelBytes = 2;
    }
    if (!pixelBytes || !target.ptr ||
        target.size < VkDeviceSize(pixelBytes) * w * h * range.layerCount) {
        throw std::runtime_error("Invalid readback format or size");
    }
    transition(cmd, copyFrom);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {range.aspectMask, level, 0, range.layerCount};
    copy.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(cmd, handle, use.layout, target.handle, 1, &copy);
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace fly
