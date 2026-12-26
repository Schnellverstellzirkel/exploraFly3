#pragma once
#include "frames.hpp"
#include <SDL2/SDL.h>
#include <vector>

namespace fly {
struct Host {
    SDL_Window *window{};
    Gpu gpu;
    VkExtent2D extent{};
    VkFormat format{};
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;

    Host() = default;
    Host(const Host &) = delete;
    Host &operator=(const Host &) = delete;
    ~Host();
    void open(const char *title, int width, int height, bool full = false, bool sync = false,
              bool timing = false);
    void handle(const SDL_Event &event);
    bool focused() const;
    bool minimized() const;
    bool fullscreen() const;
    bool vsync() const { return synchronized; }
    void setFullscreen(bool full);
    void setVsync(bool sync);
    size_t imageCount() const { return images.size(); }

    // Poll events, then acquire. On success the slot's prior report is available.
    // Call frame->begin(), record rendering and present() exactly once per acquired slot.
    // A null slot means no image this tick. Retry after pumping events.
    // Pass false for a screenshot to keep the result in the offscreen image.
    Frame *acquire(bool direct = true);
    void present(Image &source);
    void drain() { frames.drain(); }

  private:
    struct Target {
        VkImage image{};
        VkImageView view{};
        VkImageMemoryBarrier2 begin{};
        VkSemaphore ready{};
        VkFence retired{};
        bool pending{};
    };
    Frames frames;
    std::array<VkSemaphore, framesInFlight> acquired{};
    std::vector<Target> images;
    VkSurfaceKHR surface{};
    VkSwapchainKHR swapchain{};
    VkPresentModeKHR compatibleFastMode = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t windowId{}, slot{}, imageIndex = UINT32_MAX;
    uint64_t presentId{};
    bool started{}, synchronized{}, dirty{}, outdated{}, lost{}, suboptimal{};

    void createSurface();
    void releaseSwapchain();
    bool configure();
    bool status(VkResult result, const char *operation);
};

// Declare after every resource referenced by submitted frames, including a renderer
// held by an optional or a unique_ptr. Handles exception unwinding as well as exit.
struct HostDrain {
    Host &host;
    ~HostDrain() {
        if (host.gpu.device) {
            vkDeviceWaitIdle(host.gpu.device);
        }
    }
};
} // namespace fly
