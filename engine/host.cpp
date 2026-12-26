#include "host.hpp"
#include <SDL2/SDL_vulkan.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace fly {
namespace {
[[noreturn]] void fail(const char *what) {
    throw std::runtime_error(std::string(what) + " failed (" + SDL_GetError() + ")");
}

constexpr Uint32 subsystems = SDL_INIT_VIDEO | SDL_INIT_EVENTS;

VkPresentModeKHR chooseFastMode(VkPhysicalDevice device, VkSurfaceKHR surface) {
    uint32_t count = 0;
    VK_TRY(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &count, nullptr));
    std::vector<VkPresentModeKHR> modes(count);
    VK_TRY(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &count, modes.data()));
    for (auto wanted : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) {
        if (std::find(modes.begin(), modes.end(), wanted) != modes.end()) {
            return wanted;
        }
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

bool canSwitch(const Gpu &gpu, VkSurfaceKHR surface, VkPresentModeKHR from, VkPresentModeKHR to,
               uint32_t count) {
    if (!gpu.presentFences || from == to) {
        return false;
    }
    auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR>(
        vkGetInstanceProcAddr(gpu.instance, "vkGetPhysicalDeviceSurfaceCapabilities2KHR"));
    if (!query) {
        return false;
    }
    // Both modes must permit our image count. A future longer mode list
    // can omit the alternate mode here, in which case recreation still works.
    for (auto mode : {from, to}) {
        VkSurfacePresentModeEXT selected{VK_STRUCTURE_TYPE_SURFACE_PRESENT_MODE_EXT, nullptr, mode};
        VkPhysicalDeviceSurfaceInfo2KHR input{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR,
                                              &selected, surface};
        VkPresentModeKHR modes[8];
        VkSurfacePresentModeCompatibilityEXT compatible{
            VK_STRUCTURE_TYPE_SURFACE_PRESENT_MODE_COMPATIBILITY_EXT, nullptr, std::size(modes),
            modes};
        VkSurfaceCapabilities2KHR out{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR, &compatible};
        if (query(gpu.physical, &input, &out) != VK_SUCCESS) {
            return false;
        }
        auto &caps = out.surfaceCapabilities;
        auto end = modes + compatible.presentModeCount;
        if (count < caps.minImageCount || (caps.maxImageCount && count > caps.maxImageCount) ||
            std::find(modes, end, mode == from ? to : from) == end) {
            return false;
        }
    }
    return true;
}

VkExtent2D drawable(SDL_Window *window, const VkSurfaceCapabilitiesKHR &caps) {
    if (caps.currentExtent.width != UINT32_MAX) {
        return caps.currentExtent;
    }
    int w, h;
    SDL_Vulkan_GetDrawableSize(window, &w, &h);
    auto lo = caps.minImageExtent, hi = caps.maxImageExtent;
    if (w < 1 || h < 1 || hi.width < lo.width || hi.height < lo.height) {
        return {};
    }
    return {std::clamp(uint32_t(w), lo.width, hi.width),
            std::clamp(uint32_t(h), lo.height, hi.height)};
}

VkImageMemoryBarrier2 transition(VkImage image, Use before, Use after) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = before.stage;
    b.srcAccessMask = before.access;
    b.dstStageMask = after.stage;
    b.dstAccessMask = after.access;
    b.oldLayout = before.layout;
    b.newLayout = after.layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return b;
}

void transfer(VkCommandBuffer cmd, Image &source, VkImage destination, VkFormat format,
              VkExtent2D extent) {
    // Discard the old back buffer. Its first transition must still follow the
    // acquisition wait at ALL_TRANSFER in Frame::submit.
    constexpr Use discard{VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0};
    constexpr Use display{VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0};
    VkImageMemoryBarrier2 barriers[]{transition(source.handle, source.use, copyFrom),
                                     transition(destination, discard, copyTo)};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 2;
    dependency.pImageMemoryBarriers = barriers;
    vkCmdPipelineBarrier2(cmd, &dependency);
    source.use = copyFrom;
    bool native = source.extent.width == extent.width && source.extent.height == extent.height;
    constexpr VkImageSubresourceLayers layer{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    if (native && source.format == format) {
        VkImageCopy region{layer, {}, layer, {}, {extent.width, extent.height, 1}};
        vkCmdCopyImage(cmd, source.handle, copyFrom.layout, destination, copyTo.layout, 1, &region);
    } else {
        VkImageBlit region{};
        region.srcSubresource = region.dstSubresource = layer;
        region.srcOffsets[1] = {int(source.extent.width), int(source.extent.height), 1};
        region.dstOffsets[1] = {int(extent.width), int(extent.height), 1};
        vkCmdBlitImage(cmd, source.handle, copyFrom.layout, destination, copyTo.layout, 1, &region,
                       native ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    }
    barriers[0] = transition(destination, copyTo, display);
    dependency.imageMemoryBarrierCount = 1;
    vkCmdPipelineBarrier2(cmd, &dependency);
}
} // namespace

Host::~Host() {
    if (gpu.device) {
        if (imageIndex != UINT32_MAX) {
            // The caller exited between acquire and submit. Consume the pending
            // semaphore signal before destroying its image and synchronization objects.
            VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
            wait.semaphore = acquired[slot];
            wait.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
            submit.waitSemaphoreInfoCount = 1;
            submit.pWaitSemaphoreInfos = &wait;
            vkQueueSubmit2(gpu.queue, 1, &submit, VK_NULL_HANDLE);
        }
        vkDeviceWaitIdle(gpu.device);
        releaseSwapchain();
        for (auto sem : acquired) {
            vkDestroySemaphore(gpu.device, sem, nullptr);
        }
    }
    if (surface) {
        vkDestroySurfaceKHR(gpu.instance, surface, nullptr);
    }
    if (window) {
        SDL_DestroyWindow(window);
    }
    if (started) {
        SDL_QuitSubSystem(subsystems);
    }
}

void Host::createSurface() {
    if (!SDL_Vulkan_CreateSurface(window, gpu.instance, &surface)) {
        fail("SDL_Vulkan_CreateSurface");
    }
}

void Host::open(const char *title, int width, int height, bool full, bool sync, bool timing) {
    if (started || width < 1 || height < 1) {
        throw std::runtime_error("Invalid window creation");
    }
    if (std::getenv("WAYLAND_DISPLAY")) {
        SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "wayland,x11", SDL_HINT_DEFAULT);
    }
    if (SDL_InitSubSystem(subsystems) < 0) {
        fail("SDL_InitSubSystem");
    }
    started = true;
    Uint32 flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (full) {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                              flags);
    if (!window) {
        fail("SDL_CreateWindow");
    }
    windowId = SDL_GetWindowID(window);
    unsigned count = 0;
    if (!SDL_Vulkan_GetInstanceExtensions(window, &count, nullptr)) {
        fail("SDL_Vulkan_GetInstanceExtensions");
    }
    std::vector<const char *> extensions(count);
    if (!SDL_Vulkan_GetInstanceExtensions(window, &count, extensions.data())) {
        fail("SDL_Vulkan_GetInstanceExtensions");
    }
    gpu.createInstance(extensions);
    createSurface();
    gpu.createDevice(surface);
    frames.create(gpu, timing);
    for (auto &sem : acquired) {
        VkSemaphoreCreateInfo create{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK_TRY(vkCreateSemaphore(gpu.device, &create, nullptr, &sem));
    }
    synchronized = sync;
    dirty = true;
    configure();
}

bool Host::focused() const {
    // On X11 the minimize notification can precede keyboard focus loss.
    auto flags = SDL_GetWindowFlags(window);
    return (flags & SDL_WINDOW_INPUT_FOCUS) &&
           !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN));
}

bool Host::minimized() const {
    return SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN);
}

bool Host::fullscreen() const {
    return SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN;
}

void Host::setFullscreen(bool full) {
    if (full != fullscreen()) {
        if (SDL_SetWindowFullscreen(window, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) < 0) {
            fail("SDL_SetWindowFullscreen");
        }
        dirty = true;
    }
}

void Host::setVsync(bool sync) {
    if (sync != synchronized) {
        synchronized = sync;
        if (compatibleFastMode == VK_PRESENT_MODE_FIFO_KHR) {
            dirty = true;
        }
    }
}

void Host::handle(const SDL_Event &event) {
    if (event.type != SDL_WINDOWEVENT || event.window.windowID != windowId) {
        return;
    }
    switch (event.window.event) {
    case SDL_WINDOWEVENT_DISPLAY_CHANGED:
    case SDL_WINDOWEVENT_SIZE_CHANGED:
    case SDL_WINDOWEVENT_RESIZED:
    case SDL_WINDOWEVENT_SHOWN:
    case SDL_WINDOWEVENT_RESTORED:
    case SDL_WINDOWEVENT_MAXIMIZED:
        dirty = true;
        break;
    }
}

void Host::releaseSwapchain() {
    if (!swapchain) {
        return;
    }
    if (!gpu.presentFences) {
        vkQueueWaitIdle(gpu.presentQueue);
    }
    for (auto &target : images) {
        if (target.pending) {
            vkWaitForFences(gpu.device, 1, &target.retired, VK_TRUE, UINT64_MAX);
        }
        vkDestroyImageView(gpu.device, target.view, nullptr);
        vkDestroyFence(gpu.device, target.retired, nullptr);
        vkDestroySemaphore(gpu.device, target.ready, nullptr);
    }
    images.clear();
    vkDestroySwapchainKHR(gpu.device, swapchain, nullptr);
    swapchain = VK_NULL_HANDLE;
    compatibleFastMode = VK_PRESENT_MODE_FIFO_KHR;
    presentId = 0;
}

bool Host::configure() {
    if (minimized()) {
        return false;
    }
    if (lost) {
        drain();
        releaseSwapchain();
        vkDestroySurfaceKHR(gpu.instance, surface, nullptr);
        surface = VK_NULL_HANDLE;
        createSurface();
        VkBool32 supported;
        VK_TRY(vkGetPhysicalDeviceSurfaceSupportKHR(gpu.physical, gpu.presentFamily, surface,
                                                    &supported));
        if (!supported) {
            throw std::runtime_error("Presentation queue does not support replacement surface");
        }
        lost = false;
    }
    VkSurfaceCapabilitiesKHR caps;
    auto result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu.physical, surface, &caps);
    if (result == VK_ERROR_SURFACE_LOST_KHR) {
        lost = true;
        return false;
    }
    VK_TRY(result);
    auto size = drawable(window, caps);
    if (!size.width || !size.height) {
        return false;
    }
    auto fast = (!synchronized || gpu.presentFences) ? chooseFastMode(gpu.physical, surface)
                                                     : VK_PRESENT_MODE_FIFO_KHR;
    auto selected = synchronized ? VK_PRESENT_MODE_FIFO_KHR : fast;
    auto fmt = surfaceFormat(gpu.physical, surface);
    if (fmt == VK_FORMAT_UNDEFINED ||
        !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
        throw std::runtime_error("Surface no longer accepts SDR presentation transfers");
    }
    bool matches = selected == mode ||
                   (compatibleFastMode != VK_PRESENT_MODE_FIFO_KHR && fast == compatibleFastMode);
    if (swapchain && !outdated && size.width == extent.width && size.height == extent.height &&
        matches && fmt == format) {
        dirty = false;
        return true;
    }
    drain();
    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = surface;
    uint32_t maximum = caps.maxImageCount ? caps.maxImageCount : UINT32_MAX;
    // Both mailbox and immediate may retain several images between compositor
    // updates. Four avoided most late acquisitions on accelerated Xwayland.
    uint32_t desired = fast == VK_PRESENT_MODE_FIFO_KHR ? 3 : 4;
    ci.minImageCount = std::clamp(desired, caps.minImageCount, maximum);
    VkPresentModeKHR pair[]{selected, synchronized ? fast : VK_PRESENT_MODE_FIFO_KHR};
    VkSwapchainPresentModesCreateInfoEXT modes{
        VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODES_CREATE_INFO_EXT, nullptr, 2, pair};
    bool switchable = canSwitch(gpu, surface, pair[0], pair[1], ci.minImageCount);
    if (switchable) {
        ci.pNext = &modes;
    } else if (synchronized) {
        ci.minImageCount = std::clamp(3u, caps.minImageCount, maximum);
    }
    ci.imageFormat = fmt;
    ci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    ci.imageExtent = size;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    // The portable Rgba8 shader requires an RGBA view. Only the optional
    // formatless shader works with both supported swapchain formats.
    bool compatible =
        fmt == VK_FORMAT_R8G8B8A8_UNORM || (fmt == VK_FORMAT_B8G8R8A8_UNORM && gpu.nativeBgra);
    if (compatible && (caps.supportedUsageFlags & VK_IMAGE_USAGE_STORAGE_BIT)) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(gpu.physical, fmt, &props);
        auto usage = ci.imageUsage | VK_IMAGE_USAGE_STORAGE_BIT;
        VkImageFormatProperties supported;
        if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) &&
            vkGetPhysicalDeviceImageFormatProperties(gpu.physical, fmt, VK_IMAGE_TYPE_2D,
                                                     VK_IMAGE_TILING_OPTIMAL, usage, 0,
                                                     &supported) == VK_SUCCESS &&
            size.width <= supported.maxExtent.width && size.height <= supported.maxExtent.height) {
            ci.imageUsage = usage;
        }
    }
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    uint32_t families[]{gpu.family, gpu.presentFamily};
    if (gpu.family != gpu.presentFamily) {
        ci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        ci.queueFamilyIndexCount = 2;
        ci.pQueueFamilyIndices = families;
    }
    ci.preTransform = caps.currentTransform;
    for (auto alpha :
         {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
          VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR}) {
        if (caps.supportedCompositeAlpha & alpha) {
            ci.compositeAlpha = alpha;
            break;
        }
    }
    ci.presentMode = selected;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = swapchain;
    VkSwapchainKHR replacement{};
    result = vkCreateSwapchainKHR(gpu.device, &ci, nullptr, &replacement);
    // oldSwapchain is retired even if creation failed.
    releaseSwapchain();
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_SURFACE_LOST_KHR) {
        lost = result == VK_ERROR_SURFACE_LOST_KHR;
        return false;
    }
    VK_TRY(result);
    swapchain = replacement;
    uint32_t count = 0;
    VK_TRY(vkGetSwapchainImagesKHR(gpu.device, swapchain, &count, nullptr));
    std::vector<VkImage> targets(count);
    VK_TRY(vkGetSwapchainImagesKHR(gpu.device, swapchain, &count, targets.data()));
    images.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        images[i].image = targets[i];
        if (ci.imageUsage & VK_IMAGE_USAGE_STORAGE_BIT) {
            VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            v.image = targets[i];
            v.viewType = VK_IMAGE_VIEW_TYPE_2D;
            v.format = fmt;
            v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VK_TRY(vkCreateImageView(gpu.device, &v, nullptr, &images[i].view));
            constexpr Use discard{VK_IMAGE_LAYOUT_UNDEFINED, storeOnly.stage, 0};
            images[i].begin = transition(targets[i], discard, storeOnly);
        }
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK_TRY(vkCreateSemaphore(gpu.device, &sem, nullptr, &images[i].ready));
        if (gpu.presentFences) {
            VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            VK_TRY(vkCreateFence(gpu.device, &fence, nullptr, &images[i].retired));
        }
    }
    mode = selected;
    compatibleFastMode = switchable ? fast : VK_PRESENT_MODE_FIFO_KHR;
    extent = size;
    format = fmt;
    dirty = outdated = suboptimal = false;
    return true;
}

bool Host::status(VkResult result, const char *operation) {
    switch (result) {
    case VK_SUCCESS:
        return true;
    case VK_SUBOPTIMAL_KHR:
        // The acquired image is usable and its semaphore must be consumed.
        // Some compositors report this persistently even with the desired format.
        if (!suboptimal) {
            dirty = suboptimal = true;
        }
        return true;
    case VK_ERROR_SURFACE_LOST_KHR:
        lost = true;
        [[fallthrough]];
    case VK_ERROR_OUT_OF_DATE_KHR:
        dirty = outdated = true;
        return false;
    case VK_NOT_READY:
    case VK_TIMEOUT:
        return false;
    default:
        checkVk(result, operation);
        return false;
    }
}

Frame *Host::acquire(bool direct) {
    if (!gpu.device) {
        throw std::runtime_error("Window has not been opened");
    }
    if (imageIndex != UINT32_MAX) {
        throw std::runtime_error("Previous swapchain image still acquired");
    }
    if (minimized() || (dirty && !configure())) {
        return nullptr;
    }
    auto &frame = frames.slots[slot];
    frame.wait();
    constexpr uint64_t timeoutNs = 12'000'000;
    if (mode == VK_PRESENT_MODE_FIFO_KHR &&
        (synchronized || compatibleFastMode == VK_PRESENT_MODE_FIFO_KHR) && gpu.waitForPresent &&
        presentId >= framesInFlight) {
        auto result =
            gpu.waitForPresent(gpu.device, swapchain, presentId - framesInFlight + 1, timeoutNs);
        if (!status(result, "vkWaitForPresentKHR")) {
            return nullptr;
        }
    }
    uint32_t index;
    auto result = vkAcquireNextImageKHR(gpu.device, swapchain, timeoutNs, acquired[slot],
                                        VK_NULL_HANDLE, &index);
    if (!status(result, "vkAcquireNextImageKHR")) {
        return nullptr;
    }
    imageIndex = index;
    auto &target = images[index];
    if (target.pending) {
        VK_TRY(vkWaitForFences(gpu.device, 1, &target.retired, VK_TRUE, UINT64_MAX));
        VK_TRY(vkResetFences(gpu.device, 1, &target.retired));
        target.pending = false;
    }
    frame.screen = {&target.begin, direct ? target.view : VK_NULL_HANDLE, extent, false};
    return &frame;
}

void Host::present(Image &source) {
    if (imageIndex == UINT32_MAX || source.device != gpu.device ||
        source.format != VK_FORMAT_R8G8B8A8_UNORM || source.range.levelCount != 1 ||
        source.range.layerCount != 1) {
        throw std::runtime_error("Expected an acquired slot and a single RGBA8 output image");
    }
    auto &frame = frames.slots[slot];
    uint32_t index = imageIndex;
    auto &target = images[index];
    if (frame.screen.direct) {
        constexpr Use display{VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0};
        auto b = transition(target.image, storeOnly, display);
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.imageMemoryBarrierCount = 1;
        d.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(frame.cmd, &d);
    } else {
        transfer(frame.cmd, source, target.image, format, extent);
    }
    frame.mark(frame.screen.direct ? "release" : "transfer");
    frame.submit(acquired[slot], target.ready);
    frame.screen.begin = nullptr;
    frame.screen.view = VK_NULL_HANDLE;
    imageIndex = UINT32_MAX;
    slot = (slot + 1) % framesInFlight;
    VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &target.ready;
    info.swapchainCount = 1;
    info.pSwapchains = &swapchain;
    info.pImageIndices = &index;
    VkSwapchainPresentFenceInfoEXT fence{VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_EXT};
    if (target.retired) {
        fence.swapchainCount = 1;
        fence.pFences = &target.retired;
        info.pNext = &fence;
    }
    // A requested change applies to this present and persists until the next
    // change. Leave the extension off the ordinary per-frame chain.
    VkSwapchainPresentModeInfoEXT change{VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODE_INFO_EXT};
    auto desired = synchronized ? VK_PRESENT_MODE_FIFO_KHR : compatibleFastMode;
    if (compatibleFastMode != VK_PRESENT_MODE_FIFO_KHR && mode != desired) {
        mode = desired;
        change.swapchainCount = 1;
        change.pPresentModes = &mode;
        change.pNext = info.pNext;
        info.pNext = &change;
    }
    VkPresentIdKHR id{VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
    if (mode == VK_PRESENT_MODE_FIFO_KHR && gpu.waitForPresent) {
        ++presentId;
        id.swapchainCount = 1;
        id.pPresentIds = &presentId;
        id.pNext = info.pNext;
        info.pNext = &id;
    }
    auto result = vkQueuePresentKHR(gpu.presentQueue, &info);
    status(result, "vkQueuePresentKHR");
    target.pending = target.retired != VK_NULL_HANDLE;
}
} // namespace fly
