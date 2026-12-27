#pragma once
#include "pass.hpp"
#include "camera.hpp"
#include "controls.hpp"
#include "chart.hpp"
#include "pilot_pose.hpp"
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
    double boost{};        // 0..1 deployment of the fictional high-speed configuration
    V3 velocity{};         // world ground velocity, including drift
    PilotPose pilot;
};

struct Airframe;
struct Frame;
AirView airView(const Airframe &a, bool cockpit = false);
Camera cockpitCamera(const Airframe &a, double verticalFov = rad(65));

// Only the upper-left extent is active, with no lens shift.
inline constexpr VkExtent2D rearMaximum{1920, 1088};

struct RearProjection {
    Camera camera;
    VkExtent2D extent{};

    bool active() const { return extent.width != 0; }
};

RearProjection rearProjection(const Camera &eye, const AirView &craft, VkExtent2D window);

struct Aircraft {
    MovingChart course;
    Image chart;
    Buffer chartData;
    Pass chartRelief, chartPanel;
    uint32_t chartBegin{};
    VkDeviceSize chartStride{};
    bool chartVisible{};
    void updateChart(VkCommandBuffer cmd, uint32_t frame, Point origin, const Camera &eye,
                     const AirView &craft, double time);
    RotorView rotorView;
    Pass hull, panel, canopy, caster, wires, rear;
    Pass spectacles, rearSpectacles;
    uint32_t lensCount{};
    Pass hullDepth, panelDepth, hullEqual, panelEqual, canopyInside, canopyOutside;
    Image map, cockpitMap, lettering, scales, stencils, hides, fabric, glass, rearImage, rearDepth;
    Buffer rearCamera, rearIndices;
    uint32_t rearCount{};
    VkDeviceSize rearStride{};
    float focusWeight(const Camera &eye, const AirView &craft, uint32_t height) const;
    void cast(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
              float focus = 0.f);
    Buffer geometry;
    VkDeviceSize indexOffset{};
    uint32_t exteriorEnd{}, pilotEnd{}, opaqueEnd{}, sightsStart{}, end{};
    uint32_t beginRotors{}, endRotors{};
    void opaque(VkCommandBuffer cmd, uint32_t last, bool moving) const;
    void create(const Gpu &gpu, Binding scene, const Image &sky, const Image &shadow,
                const Image &cloudShade = {}, const Image &paint = {}, const Image &surround = {},
                const Image &heights = {}, const Image &lakes = {});
    void drawDepth(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
                   Image &depth);
    void drawOpaque(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
                    Image &hdr, Image &depth, bool rearReady = false);
    void drawTranslucent(VkCommandBuffer cmd, uint32_t frame, const Camera &eye,
                         const AirView &craft, Image &hdr, Image &depth, Frame *timer = nullptr);
    void draw(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
              Image &hdr, Image &depth, bool rearReady = false);
};
} // namespace fly
