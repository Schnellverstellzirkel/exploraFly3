#include "flightdecklayout.hpp"
#include <stdexcept>

namespace fly {
struct Flightdeck::State {
    deck::Type type;
    Image letters;
    Buffer batches;
    Pass pass;
    deck::GuideCache guides[framesInFlight];
    static constexpr VkDeviceSize stride = (sizeof(deck::Packet) + 255) & ~VkDeviceSize(255);

    deck::Packet *slot(uint32_t index) const {
        return reinterpret_cast<deck::Packet *>(static_cast<char *>(batches.ptr) + stride * index);
    }
};

Flightdeck::Flightdeck() = default;
Flightdeck::~Flightdeck() = default;

void Flightdeck::create(const Gpu &gpu, const Image &final) {
    if (state) {
        throw std::logic_error("Flightdeck was already created");
    }
    auto next = std::make_unique<State>();
    auto pixels = next->type.rasterize();
    next->letters.upload(gpu, {deck::Type::pitch, uint32_t(pixels.size() / deck::Type::pitch)},
                         VK_FORMAT_R8_UNORM, pixels.data(), pixels.size());
    next->batches.create(gpu, State::stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                         true);
    for (uint32_t i = 0; i < framesInFlight; ++i) {
        std::construct_at(next->slot(i));
    }
    next->pass.compute(gpu, gpu.nativeBgra ? "flightdeck.native.comp" : "flightdeck.comp",
                       {output(final), texture(next->letters, gpu.nearest),
                        storage(next->batches, State::stride)});
    state = std::move(next);
}

bool Flightdeck::draw(Frame &frame, const Image &final, const FlightdeckData &input) {
    if (input.menuSelection < 0 && !input.help && !input.performance && !input.telemetry &&
        !input.hints) {
        return false;
    }
    if (!state || frame.inFlight || frame.index >= framesInFlight) {
        throw std::logic_error("Flightdeck requires a fence-complete frame");
    }
    auto &pass = state->pass;
    auto extent = frame.screen.direct ? frame.screen.extent : final.extent;
    auto count = deck::layout(*state->slot(frame.index), state->type, extent, input,
                              &state->guides[frame.index]);
    if (!count) {
        return false;
    }

    // Always replace the current slot, including the first screenshot or
    // offscreen frame after a direct draw or swapchain replacement.
    VkDescriptorImageInfo dst{VK_NULL_HANDLE, frame.screen.direct ? frame.screen.view : final.view,
                              VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = pass.sets[frame.index];
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    write.pImageInfo = &dst;
    vkUpdateDescriptorSets(pass.device, 1, &write, 0, nullptr);

    // Both passes use GENERAL. No transition or copy for the overlay.
    VkMemoryBarrier2 ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    ready.srcStageMask = ready.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    ready.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    ready.dstAccessMask =
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &ready;
    vkCmdPipelineBarrier2(frame.cmd, &d);
    pass.bind(frame.cmd, frame.index);
    // The short live strips need more parallelism per piece than the
    // control sheet, which already supplies over a thousand workgroups.
    vkCmdDispatch(frame.cmd, count, input.help || input.hints ? 2 : 8, 1);
    return true;
}
} // namespace fly
