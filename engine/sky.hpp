#pragma once
#include "air.hpp"
#include "pass.hpp"
#include "camera.hpp"
#include "skycheck.hpp"

namespace fly {
struct Light {
    V3 sun = orientation(rad(25), rad(7)).forward;
    double exposure = 12;
};

struct alignas(16) SkyFrame {
    Lens lens;
    F4 sun;     // XYZ direction. W observer height in km
    F4 direct;  // RGB beam irradiance. W apparent horizon (radians)
    F4 ambient; // RGB horizontal diffuse sky irradiance / pi. W exposure
};

struct Sky {
    air::Sun sun;
    air::Scatter scatter;
    Irradiance irradiance;
    Image direct, indirect, view;
    Pass builder;
    void create(const Gpu &gpu, VkExtent2D dims = {96, 96});
    SkyFrame frame(Camera camera, double aspect, Light light) const;
    void draw(VkCommandBuffer cmd, const SkyFrame &state, int steps = 20);
};
} // namespace fly
