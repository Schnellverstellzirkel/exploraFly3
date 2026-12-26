#pragma once
#include "frames.hpp"
#include "optics.hpp"

namespace fly {
// Shared by survey flights and reconstructed camera paths. Both supply the
// same radiance and signed axial depth, independent of how surfaces are drawn.
enum class Projection { wide, rectified };

struct CameraPipeline {
    Image hdr, final;
    Optics optics;

    // The compressed picture has its own sampling lattice. Keep square
    // pixels at arbitrary aspect ratios and never magnify a smaller source.
    static constexpr VkExtent2D captureExtent(VkExtent2D image) {
        constexpr unsigned lines = 1080;
        if (image.height <= lines) {
            return image;
        }
        unsigned width =
            unsigned((uint64_t(image.width) * (lines / 2) + image.height / 2) / image.height);
        return {std::min(image.width, std::max(2u, width * 2)), lines};
    }

    Image recording[2];
    Image glareTight, glareScratch, glareWide;
    Pass glareExtract[2], glareQuarterH, glareQuarterV, glareWidePass;
    Pass footage[2], playback[2];
    VkSampler glareSampler{};
    VkImageView boundHistory[2][framesInFlight]{};
    bool predicting{};
    void allocateSensor(const Gpu &gpu, VkExtent2D size);
    void createOptics(const Gpu &gpu);
    void resolve(VkCommandBuffer cmd, uint32_t frame, bool temporal, bool glasses,
                 const Pass &display, Frame *timer, Projection projection = Projection::wide);
};
} // namespace fly
