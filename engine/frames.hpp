#pragma once
#include "pass.hpp"
#include <array>

namespace fly {
constexpr int maxMarks = 24;

struct Times {
    uint32_t count{};
    const char *names[maxMarks]{};
    double ms[maxMarks]{};
    double total{};
};

struct Frame {
    const Gpu *gpu{};
    VkCommandBuffer cmd{};
    VkFence fence{};
    VkQueryPool queries{};
    uint32_t index{};
    Times report{};
    bool inFlight{};
    // A windowed frame borrows a storage view only until present().
    struct {
        const VkImageMemoryBarrier2 *begin{};
        VkImageView view{};
        VkExtent2D extent{};
        bool direct{};
    } screen;
    Frame() = default;
    Frame(const Frame &) = delete;
    Frame &operator=(const Frame &) = delete;
    ~Frame();
    void create(const Gpu &owner, uint32_t slot, bool timing = true);
    void wait();
    VkCommandBuffer begin();
    void mark(const char *label);
    void submit(VkSemaphore acquired = {}, VkSemaphore finished = {});
};

struct Frames {
    std::array<Frame, framesInFlight> slots;
    void create(const Gpu &gpu, bool timing = true);
    void drain();
};

// Call once before binding the final display compute pass. Only the current
// (fence-complete) descriptor set is modified. A matching view may bypass fallback.
void prepareDisplay(VkCommandBuffer cmd, uint32_t slot, const Pass &pass, uint32_t binding,
                    Image &fallback, Frame *frame);

inline void measure(Frame *frame, const char *name) {
    if (frame) {
        frame->mark(name);
    }
}
} // namespace fly
