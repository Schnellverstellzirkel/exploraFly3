#pragma once
#include "air.hpp"
#include "pass.hpp"

namespace fly {
struct Sky;
struct SkyFrame;

// Mean solar angular radius at one astronomical unit. Keep in sync with
// sunRadius in shaders/sky.glsl.
inline constexpr double solarRadius = .00465;
struct SolarBeam {
    V3 normal;       // unit extraterrestrial irradiance
    double visible;  // geometric fraction for the image of the sun
};
SolarBeam finiteSun(const air::Sun &sun, double h, double mu);

// Correction to horizontal irradiance scaled by (1 + n.z) / 2. Terms use
// a sun-aligned frame. The first two W components hold its horizontal axis.
struct SkyTilt {
    F4 horizon, first, slope, second, radial, bend, quad;
};

// Downwelling irradiance over a horizontal receiver divided by pi. This
// table shares coordinates with the scattering source. Only its ground row
// also goes to the GPU. The direct solar beam remains separate.
struct Irradiance {
    air::Scatter table, horizon, first, slope, second, radial, bend, quad;
    SkyTilt tilt(const SkyFrame &frame) const;
    void build(const air::Sun &sun, const air::Scatter &scatter);

    V3 atHeight(double h, double mu) const { return table.atHeight(h, mu); }
};

// The reflected sky originates at the water surface. Camera motion and
// changes in horizontal solar azimuth reuse the previous map. Each Sky
// owns one receiver descriptor, populated once during setup.
struct Receiver {
    Image view;
    void create(const Gpu &gpu, Sky &sky, VkExtent2D dims = {96, 80});
    bool draw(VkCommandBuffer cmd, const Sky &sky, const SkyFrame &state,
              double levelMetres, int steps = 20);
    void invalidate() { lastHeight = -1; }

  private:
    float lastHeight{-1}, lastSun{-2};
    int lastSteps{};
};
} // namespace fly
