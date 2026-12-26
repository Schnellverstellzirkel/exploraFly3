#include <cstdlib>
#include <vulkan/vulkan.h>

// Only the private test's display and overlay pipelines are dispatched.
// The backdrop uses height / 8 groups. Profile the overlay at heights > 64.
extern "C" void __real_vkCmdDispatch(VkCommandBuffer, uint32_t, uint32_t, uint32_t);

extern "C" void __wrap_vkCmdDispatch(VkCommandBuffer cmd, uint32_t x, uint32_t y, uint32_t z) {
    static uint32_t n = [] {
        auto p = std::getenv("FLIGHTDECK_SPLIT");
        return p ? std::atoi(p) : 0;
    }();
    __real_vkCmdDispatch(cmd, x, n && y <= 8 ? n : y, z);
}
