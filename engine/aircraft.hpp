#pragma once
#include "pass.hpp"
#include "camera.hpp"
#include "controls.hpp"
#include "rotorview.hpp"

namespace fly {
struct AirView {
    bool visible{}, cockpit{};
    Point centre{};
    Axes axes{};
    Pilot controls{};
    double frontAngle{}, rearAngle{}, rpm{};
    double speed{}, altitude{}, load{}, climb{}, power{};
    double slip{}, headingRate{};
    double clearance{-1.}; // height over ground or water in metres, negative if unavailable
    double lever{-1.};     // commanded fraction before engine lag, falls back to power
};

struct Airframe;
AirView airView(const Airframe &a, bool cockpit = false);
Camera cockpitCamera(const Airframe &a, double verticalFov = rad(65));

struct Aircraft {
    RotorView rotorView;
    Pass hull, panel, canopy, caster;
    Image map, lettering, scales, stencils;
    void cast(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft);
    Buffer geometry;
    VkDeviceSize indexOffset{};
    uint32_t exteriorEnd{}, pilotEnd{}, opaqueEnd{}, end{};
    uint32_t beginRotors{}, endRotors{};
    void opaque(VkCommandBuffer cmd, uint32_t last, bool moving) const;
    void create(const Gpu &gpu, Binding scene, const Image &sky, const Image &shadow,
                const Image &cloudShade = {}, const Image &paint = {}, const Image &surround = {});
    void draw(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
              Image &hdr, Image &depth);
};
} // namespace fly
