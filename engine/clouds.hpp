#pragma once
#include "frames.hpp"
#include "air.hpp"
#include "wind.hpp"

namespace fly {
// Directional in-scattering due to a collimated beam and an isotropic
// hemisphere. Two half floats at each depth pair and scattering angle.
struct CloudSource {
    static constexpr int lengths = 42, angles = 65;
    std::array<std::array<uint16_t, 2>, lengths * lengths * angles> pixels;
};

// Transmission of unit directional and isotropic incident flux by a
// homogeneous cloud column. Columns use cosine and rows use log₂ depth.
struct CloudSlab : air::Table<65, 73> {
    void build(CloudSource *source = nullptr);
};

struct Sky;

struct Weather {
    V3 wind = Wind{}.aloft(); // horizontal advection, m/s
    V3 offset{};              // initial horizontal displacement, m
    double base = 2280.;      // lower boundary above sea level, m
    double cover = .4;        // fraction of cloudy ground columns
    double ice = 0.;          // upper ice-cloud area fraction
    F4 phase(Point eye, double seconds) const;
    void lighting(const Sky &sky, V3 towardSun, F4 &beam, F4 &diffuse) const;
};

struct Clouds {
    static constexpr uint32_t width = 512, slices = 32, noiseWidth = 64;
    static constexpr double period = 32768.;
    Image eddies, body, shade, flux, slabs, source;
    Image view, mirror;
    Pass rays;
    bool hasDepth{}, hasMirrorDepth{};
    Mip levels[6];
    Pass shape, shadow, spread, distance, paths;

    void create(const Gpu &gpu);
    static void allocateViews(const Gpu &gpu, VkExtent2D size, VkExtent2D reflected,
                              Image &mainView, Image &reflection);
    void createViews(const Gpu &gpu, Binding scene, VkExtent2D size, VkExtent2D reflected,
                     const Image *depth = nullptr, const Image *mirrorDepth = nullptr);
    bool draw(VkCommandBuffer cmd, uint32_t frame, double cover, bool needMirror = true);
    static std::array<float, 2> saturation(double cover);
    void fill(VkCommandBuffer cmd, double cover, Frame *timer = nullptr);
    bool update(VkCommandBuffer cmd, V3 towardSun, double cover);

  private:
    F4 last{};
    double amount = -1.;
};
} // namespace fly
