#include "aircraft.hpp"
#include "frames.hpp"
#include "wyvern.hpp"
#include "flight.hpp"
#include "heights.hpp"
#include "lettering.hpp"
#include "cockpit_faces.hpp"
#include "seat_fabric.hpp"
#include "glass.hpp"
#include "aviator.hpp"
#include "stencil.hpp"
#include "aircraftlight.hpp"
#include "rigging.hpp"
#include "rearview.hpp"
#include "rearcrop.hpp"
#include <cstring>

namespace fly {
namespace {
struct State {
    F4 origin, x, y, z, controls, rotors, instruments, engine;
};

static_assert(sizeof(State) == 128);

using wyvern::RearState;

wyvern::RearWindow rearWindow(const Camera &eye, const AirView &craft, VkExtent2D extent) {
    using namespace wyvern;
    if (!craft.visible || !craft.cockpit || !extent.width || !extent.height) {
        return {};
    }
    // Conservative sphere against a rectilinear camera frustum.
    constexpr double radius = .067;
    V3 offset = craft.centre - eye.eye + craft.axes.world(mirrorCentre);
    V3 p = eye.axes.local(offset);
    if (p.y + radius <= eye.nearPlane) {
        return {};
    }
    double ty = std::tan(eye.verticalFov * .5), tx = ty * extent.width / extent.height;
    auto outside = [&](double v, double t) {
        return std::abs(v) > p.y * t + radius * std::sqrt(1. + t * t);
    };
    if (outside(p.x, tx) || outside(p.z, ty)) {
        return {};
    }
    V3 observer = craft.axes.local(eye.eye - craft.centre);
    Axes axes{craft.axes.local(eye.axes.right), craft.axes.local(eye.axes.forward),
              craft.axes.local(eye.axes.up)};
    return RearWindow::fit(observer, axes, tx, ty, extent.width, extent.height, rearMaximum.width,
                           rearMaximum.height);
}

RearState rearParameters(const Camera &eye, const AirView &craft, VkExtent2D extent) {
    auto active = rearWindow(eye, craft, extent);
    if (!active.width) {
        return {};
    }
    return RearState::encode(craft.axes.local(eye.eye - craft.centre), active.view,
                             double(active.width) / rearMaximum.width,
                             double(active.height) / rearMaximum.height);
}

void beginRear(VkCommandBuffer cmd, Image &color, Image &depth, const RearState &view) {
    VkExtent2D extent{uint32_t(std::lround(float(color.extent.width) * view.side.w)),
                      uint32_t(std::lround(float(color.extent.height) * view.up.w))};
    bool ready = view.ahead.w > 0.f;
    auto use = colorWrite;
    if (ready) {
        use.access |= VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
    }
    color.transition(cmd, use);
    depth.transition(cmd, depthWrite);
    VkRenderingAttachmentInfo c{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, d = c;
    c.imageView = color.view;
    c.imageLayout = colorWrite.layout;
    c.loadOp = ready ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
    c.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    d.imageView = depth.view;
    d.imageLayout = depthWrite.layout;
    d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    d.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent = extent;
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &c;
    info.pDepthAttachment = &d;
    vkCmdBeginRendering(cmd, &info);
    VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &info.renderArea);
}
} // namespace

RearProjection rearProjection(const Camera &eye, const AirView &craft, VkExtent2D extent) {
    auto frame = rearWindow(eye, craft, extent);
    if (!frame.width) {
        return {};
    }
    auto axes = frame.view.axes;
    return {
        {craft.centre + craft.axes.world(frame.view.centre),
         {craft.axes.world(axes.right), craft.axes.world(axes.forward), craft.axes.world(axes.up)},
         2. * std::atan(frame.view.height),
         .035},
        {frame.width, frame.height}};
}

AirView airView(const Airframe &a, bool cockpit) {
    Axes axes = a.pose.axes();
    V3 f = axes.forward, df = axes.world(cross(a.rates, north));
    double turn = (f.y * df.x - f.x * df.y) / std::max(.0001, f.x * f.x + f.y * f.y);
    return {true,
            cockpit,
            a.location,
            axes,
            a.actuators,
            a.rotorPhase,
            wyvern::rearOffset - a.rotorPhase,
            a.rpm,
            a.speed,
            a.location.z,
            a.load,
            a.velocity.z,
            a.power,
            a.beta,
            turn,
            -1.,
            a.lever,
            a.boost,
            a.velocity};
}

Camera cockpitCamera(const Airframe &a, double verticalFov) {
    Rotation glance = spin(-east * rad(6.5));
    return {a.location + a.pose * wyvern::eye, (a.pose * glance).axes(), verticalFov, .035};
}

void Aircraft::create(const Gpu &gpu, Binding scene, const Image &sky, const Image &shadow,
                      const Image &cloudShade, const Image &paint, const Image &surround,
                      const Image &heights, const Image &lakes) {
    auto mesh = wyvern::build();
    exteriorEnd = mesh.hull;
    pilotEnd = mesh.pilot;
    opaqueEnd = mesh.inside;
    end = mesh.transparent;
    lensCount = uint32_t(mesh.indices.size()) - end;
    beginRotors = mesh.beginRotors;
    endRotors = mesh.endRotors;
    uint32_t firstGlass = opaqueEnd + wyvern::riggingIndices;
    sightsStart = end;
    while (sightsStart >= firstGlass + 3) {
        const auto &v = mesh.vertices[mesh.indices[sightsStart - 1]];
        if (int(v.point.w) == wyvern::glass && v.param.w > .5f) {
            sightsStart -= 3;
        } else {
            break;
        }
    }
    // Both passes fetch the mesh every frame. Leave a single immutable
    // copy in device-local memory instead of streaming it over PCIe.
    indexOffset = mesh.vertices.size() * sizeof(wyvern::Vertex);
    wyvern::uploadAircraftLight(gpu, mesh, geometry);
    Binding vertices = storage(geometry);
    vertices.buffer.range = indexOffset;
    {
        wyvern::Lettering type;
        lettering.upload(gpu, {type.width, type.width}, VK_FORMAT_R8G8B8A8_UNORM, type.atlas.data(),
                         type.atlas.size() * sizeof(wyvern::Lettering::Ink), type.levels);
        wyvern::Faces faces(type);
        scales.upload(gpu, {faces.width, faces.height}, VK_FORMAT_R8G8B8A8_UNORM,
                      faces.atlas.data(), faces.atlas.size(), faces.levels);
        wyvern::Stencil ink(type);
        stencils.upload(gpu, {ink.width, ink.width}, VK_FORMAT_R8G8B8A8_UNORM, ink.atlas.data(),
                        ink.atlas.size() * sizeof(wyvern::Stencil::Ink), ink.levels);
    }
    GlassWear(0x8a4c02).upload(gpu, glass);
    wyvern::uploadSeatFinish(gpu, hides);
    {
        wyvern::Twill cloth;
        fabric.upload(gpu, {cloth.width, cloth.width}, VK_FORMAT_R8G8B8A8_UNORM, cloth.atlas.data(),
                      cloth.atlas.size(), cloth.levels);
    }
    map.create(gpu, {1536, 1536}, VK_FORMAT_D16_UNORM,
               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    cockpitMap.create(gpu, {2048, 2048}, map.format,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    rotorView.create(gpu, mesh, scene, sky, shadow, map, cloudShade, surround);
    caster.graphics(gpu, "wyvern.vert", nullptr, {.depth = map.format, .cull = VK_CULL_MODE_NONE},
                    {scene, vertices}, sizeof(State));
    rearImage.create(gpu, rearMaximum, VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                         VK_IMAGE_USAGE_STORAGE_BIT);
    rearDepth.create(gpu, rearMaximum, VK_FORMAT_D32_SFLOAT,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    VkDeviceSize a = gpu.properties.limits.minUniformBufferOffsetAlignment;
    rearStride = (sizeof(RearState) + a - 1) / a * a;
    rearCamera.create(gpu, rearStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto kept = wyvern::RearCone{}.select(mesh);
    rearCount = kept.size();
    if (rearCount) {
        if (rearCount & 1) {
            kept.push_back(0);
        }
        rearIndices.upload(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, kept.data(),
                           kept.size() * sizeof(uint16_t));
    }
    auto configure = [&](Pass &pass, const char *vert, const char *frag, Raster mode,
                         bool reflected = false) {
        auto bindings = {scene,
                         vertices,
                         texture(sky, gpu.linear),
                         texture(shadow, gpu.repeat),
                         texture(map, gpu.nearest),
                         slot(5, texture(cloudShade.view ? cloudShade : shadow, gpu.repeat)),
                         slot(6, texture(lettering, gpu.linear)),
                         slot(7, texture(paint.view ? paint : sky, gpu.repeat)),
                         slot(8, texture(surround.view ? surround : sky, gpu.linear)),
                         slot(9, texture(stencils, gpu.linear)),
                         slot(10, texture(hides, gpu.repeat)),
                         slot(11, texture(scales, gpu.linear)),
                         slot(12, uniform(rearCamera, rearStride)),
                         slot(13, texture(reflected ? sky : rearImage, gpu.linear)),
                         slot(14, texture(cockpitMap, gpu.nearest)),
                         slot(17, texture(fabric, gpu.repeat)),
                         slot(18, texture(glass, gpu.repeat))};
        pass.graphics(gpu, vert, frag, mode, bindings, sizeof(State));
    };
    Raster depthOnly{};
    hullDepth.graphics(gpu, "wyvern.vert", nullptr, depthOnly, {scene, vertices}, sizeof(State));
    panelDepth.graphics(gpu, "panel.vert", nullptr, depthOnly,
                        {scene, vertices, slot(3, texture(shadow, gpu.repeat)),
                         slot(5, texture(cloudShade.view ? cloudShade : shadow, gpu.repeat))},
                        sizeof(State));
    Raster mode{VK_FORMAT_R16G16B16A16_SFLOAT};
    if (heights.view && lakes.view) {
        chartBegin = mesh.chartBegin;
        chart.create(gpu, {MovingChart::side, MovingChart::side}, VK_FORMAT_R8G8B8A8_UNORM,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        chartStride = (sizeof(MovingChart::Display) + a - 1) / a * a;
        chartData.create(gpu, chartStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         true);
        chartRelief.compute(
            gpu, "chart.comp",
            {texture(heights, gpu.linear), texture(lakes, gpu.linear), output(chart)}, sizeof(F4));
        chartPanel.graphics(gpu, "panel.vert", "chart.frag", mode,
                            {scene, vertices, texture(chart, gpu.linear),
                             texture(shadow, gpu.repeat), uniform(chartData, chartStride),
                             texture(cloudShade.view ? cloudShade : shadow, gpu.repeat),
                             texture(lettering, gpu.linear),
                             slot(8, texture(surround.view ? surround : sky, gpu.linear)),
                             slot(14, texture(cockpitMap, gpu.nearest))},
                            sizeof(State));
    }
    configure(hull, "wyvern.vert", "wyvern.frag", mode);
    configure(rear, "rearview.vert", "wyvern.frag", mode, true);
    configure(panel, "panel.vert", "panel.frag", mode);
    Raster equalMode = mode;
    equalMode.writeDepth = false;
    equalMode.depthCompare = VK_COMPARE_OP_EQUAL;
    configure(hullEqual, "wyvern.vert", "wyvern.frag", equalMode);
    configure(panelEqual, "panel.vert", "panel.frag", equalMode);
    mode.cull = VK_CULL_MODE_NONE;
    mode.writeDepth = false;
    mode.blend = true;
    configure(spectacles, "wyvern.vert", "spectacles.frag", mode);
    configure(rearSpectacles, "rearview.vert", "spectacles.frag", mode, true);
    configure(canopy, "glazing.vert", "glazing.frag", mode);
    mode.cull = VK_CULL_MODE_FRONT_BIT;
    configure(canopyInside, "glazing.vert", "glazing.frag", mode);
    mode.cull = VK_CULL_MODE_BACK_BIT;
    configure(canopyOutside, "glazing.vert", "glazing.frag", mode);
    mode.cull = VK_CULL_MODE_NONE;
    mode.prefiltered = true;
    configure(wires, "wyvern.vert", "rigging.frag", mode);
}

void Aircraft::updateChart(VkCommandBuffer cmd, uint32_t frame, Point origin, const Camera &eye,
                           const AirView &craft, double time) {
    chartVisible = false;
    if (!chart.view || !craft.visible) {
        course.located = false;
        return;
    }
    course.observe(craft.centre, craft.velocity, craft.axes.forward, time);
    // Keep recording the path in chase view without repainting a hidden map.
    if (!craft.cockpit && norm2(eye.eye - craft.centre) > 16.) {
        return;
    }
    if (course.centre(origin)) {
        auto cell = (course.anchor - origin) / gridStep;
        F4 centre{float(cell.x), float(cell.y), float(MovingChart::spacing / gridStep),
                  float(MovingChart::spacing)};
        chart.transition(cmd, storeOnly);
        chartRelief.bind(cmd, frame, &centre);
        vkCmdDispatch(cmd, MovingChart::side / 8, MovingChart::side / 8, 1);
        chart.transition(cmd, sampled);
    }
    auto data = course.display(craft.velocity);
    std::memcpy(static_cast<char *>(chartData.ptr) + chartStride * frame, &data, sizeof data);
    chartVisible = true;
}

static State parameters(const Camera &eye, const AirView &craft) {
    const auto &p = craft.controls;
    V3 f = craft.axes.forward;
    double bank = std::atan2(-craft.axes.right.z, craft.axes.up.z);
    double pitch = std::asin(std::clamp(f.z, -1., 1.));
    double heading = std::atan2(f.x, f.y);
    // Ideal subsonic pitot-static reading, calibrated at standard sea level.
    constexpr double sound = 340.294;
    double temp = 1. - 2.25577e-5 * std::clamp(craft.altitude, -500., 11000.);
    double pressure = airDensity(craft.altitude) * temp / 1.225;
    double speed2 = craft.speed * craft.speed / (temp * sound * sound);
    double impact = pressure * (std::pow(1. + .2 * speed2, 3.5) - 1.);
    double knots = sound * std::sqrt(5. * (std::pow(1. + impact, 2. / 7.) - 1.)) / knot;
    // The sign separates outside and inside. The nonzero magnitude
    // carries the pilot's lever independently of the lagged shaft power.
    double lever = std::clamp(craft.lever < 0. ? craft.power : craft.lever, 0., 1.);
    return State{
        pack(craft.centre - eye.eye, (craft.cockpit ? 1. : -1.) * (1. + lever)),
        pack(craft.axes.right, bank),
        pack(craft.axes.forward, pitch),
        pack(craft.axes.up, heading),
        {float(p.pitch), float(p.roll), float(p.yaw), float(p.brake)},
        {float(craft.frontAngle), float(craft.rearAngle), float(craft.rpm), float(craft.power)},
        // The hull and caster need wing deployment. Only the cockpit
        // pass uses this component for the Mach meter's true airspeed.
        {float(std::clamp(craft.boost, 0., 1.)), float(craft.altitude), float(craft.load),
         float(craft.climb)},
        // Positive w is reserved for the shadow pass. Zero denotes missing radar altitude.
        {float(knots), float(craft.slip), float(craft.headingRate),
         craft.clearance < 0. ? 0.f : float(-1. - craft.clearance)}};
}

void Aircraft::opaque(VkCommandBuffer cmd, uint32_t last, bool moving) const {
    if (moving) {
        // Swept blade coverage is evaluated separately in both passes.
        vkCmdDrawIndexed(cmd, beginRotors, 1, 0, 0, 0);
        vkCmdDrawIndexed(cmd, last - endRotors, 1, endRotors, 0, 0);
    } else {
        vkCmdDrawIndexed(cmd, last, 1, 0, 0, 0);
    }
}

float Aircraft::focusWeight(const Camera &eye, const AirView &craft, uint32_t height) const {
    // When the main projection no longer resolves a pixel near the pilot,
    // fade in the same fixed light lattice used by the on-board cameras.
    if (!craft.visible || craft.cockpit) {
        return craft.visible ? 1.f : 0.f;
    }
    auto centre = craft.centre + craft.axes.world(craft.pilot.onHead(PilotPose::skull));
    double metres = std::sqrt(norm2(centre - eye.eye));
    double texels =
        2. * metres * std::tan(.5 * eye.verticalFov) * map.extent.width / (15.75 * height);
    double t = std::clamp((1. - texels) / .45, 0., 1.);
    return float(t * t * (3. - 2. * t));
}

void Aircraft::cast(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
                    float focus) {
    bool detail = craft.visible && (craft.cockpit || focus > 0.f);
    if (craft.visible) {
        State params = parameters(eye, craft);
        // The narrow projection changes only the light-space XY window.
        // The entire aircraft, including the moving blades, can cast into it.
        auto castMap = [&](Image &target, float projection) {
            params.engine.w = projection;
            beginDrawing(cmd, nullptr, &target, true);
            vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
            caster.bind(cmd, frame, &params);
            // The pilot is hidden from the eye pass alone. The head, arms and
            // eyewear can shadow one another and the inside of the cockpit.
            opaque(cmd, opaqueEnd, craft.rpm != 0.);
            if (craft.rpm != 0.) {
                rotorView.cast(cmd, frame, &params);
            }
            vkCmdEndRendering(cmd);
        };
        castMap(map, 1.f);
        if (detail) {
            castMap(cockpitMap, 3.f);
        }
    }
    if (!cockpitMap.use.stage || detail) {
        cockpitMap.transition(cmd, sampled);
    }
    if (!map.use.stage || craft.visible) {
        map.transition(cmd, sampled);
    }
}

void Aircraft::drawDepth(VkCommandBuffer cmd, uint32_t frame, const Camera &eye,
                         const AirView &craft, Image &depth) {
    if (!craft.visible) {
        return;
    }
    State params = parameters(eye, craft);
    beginDrawing(cmd, nullptr, &depth, true);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
    hullDepth.bind(cmd, frame, &params);
    opaque(cmd, craft.cockpit ? exteriorEnd : pilotEnd, craft.rpm != 0.);
    if (opaqueEnd > pilotEnd) {
        auto instruments = params;
        instruments.instruments.x = float(craft.speed);
        panelDepth.bind(cmd, frame, &instruments);
        vkCmdDrawIndexed(cmd, opaqueEnd - pilotEnd, 1, pilotEnd, 0, 0);
    }
    vkCmdEndRendering(cmd);
}

void Aircraft::drawOpaque(VkCommandBuffer cmd, uint32_t frame, const Camera &eye,
                          const AirView &craft, Image &hdr, Image &depth, bool rearReady) {
    if (!craft.visible) {
        return;
    }
    State params = parameters(eye, craft);
    auto reflected = rearParameters(eye, craft, hdr.extent);
    reflected.ahead.w = float(rearReady);
    std::memcpy(static_cast<uint8_t *>(rearCamera.ptr) + frame * rearStride, &reflected,
                sizeof(reflected));
    if (reflected.centre.w > 0.f) {
        State surface = params;
        surface.engine.w = 2.f;
        beginRear(cmd, rearImage, rearDepth, reflected);
        rear.bind(cmd, frame, &surface);
        if (rearCount && reflected.eye.w > 0.f) {
            vkCmdBindIndexBuffer(cmd, rearIndices.handle, 0, VK_INDEX_TYPE_UINT16);
            vkCmdDrawIndexed(cmd, rearCount, 1, 0, 0, 0);
            vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, pilotEnd - endRotors, 1, endRotors, 0, 0);
        } else {
            vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
            opaque(cmd, pilotEnd, true);
        }
        rearSpectacles.bind(cmd, frame, &surface);
        vkCmdDrawIndexed(cmd, lensCount, 1, end, 0, 0);
        vkCmdEndRendering(cmd);
    }
    if (!rearImage.use.stage || reflected.centre.w > 0.f) {
        rearImage.transition(cmd, sampled);
    }
    beginDrawing(cmd, &hdr, &depth, false, {}, true);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
    hullEqual.bind(cmd, frame, &params);
    opaque(cmd, craft.cockpit ? exteriorEnd : pilotEnd, craft.rpm != 0.);
    if (opaqueEnd > pilotEnd) {
        auto instruments = params;
        instruments.instruments.x = float(craft.speed);
        panelEqual.bind(cmd, frame, &instruments);
        uint32_t stop = chartVisible ? chartBegin : opaqueEnd;
        vkCmdDrawIndexed(cmd, stop - pilotEnd, 1, pilotEnd, 0, 0);
        if (chartVisible) {
            chartPanel.bind(cmd, frame, &instruments);
            vkCmdDrawIndexed(cmd, opaqueEnd - chartBegin, 1, chartBegin, 0, 0);
        }
    }
    vkCmdEndRendering(cmd);
}

void Aircraft::drawTranslucent(VkCommandBuffer cmd, uint32_t frame, const Camera &eye,
                               const AirView &craft, Image &hdr, Image &depth, Frame *timer) {
    if (!craft.visible) {
        return;
    }
    State params = parameters(eye, craft);
    beginDrawing(cmd, &hdr, &depth, false);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
    if (!craft.cockpit) {
        spectacles.bind(cmd, frame, &params);
        vkCmdDrawIndexed(cmd, lensCount, 1, end, 0, 0);
    }
    // Both layers transmit light. From aft, the glazing is in front
    // of the running propellers. Looking aft reverses that order.
    bool behind = dot(eye.eye - craft.centre, craft.axes.forward) < 1.6;
    if (craft.rpm != 0. && behind) {
        rotorView.draw(cmd, frame, &params, hdr.extent.height);
        measure(timer, "rotors");
    }
    wires.bind(cmd, frame, &params);
    vkCmdDrawIndexed(cmd, wyvern::riggingIndices, 1, opaqueEnd, 0, 0);
    uint32_t firstGlass = opaqueEnd + wyvern::riggingIndices;
    if (sightsStart > firstGlass) {
        (craft.cockpit ? canopyInside : canopyOutside).bind(cmd, frame, &params);
        vkCmdDrawIndexed(cmd, sightsStart - firstGlass, 1, firstGlass, 0, 0);
    }
    if (end > sightsStart) {
        canopy.bind(cmd, frame, &params);
        vkCmdDrawIndexed(cmd, end - sightsStart, 1, sightsStart, 0, 0);
    }
    if (craft.rpm != 0. && !behind) {
        measure(timer, "canopy");
        rotorView.draw(cmd, frame, &params, hdr.extent.height);
    }
    vkCmdEndRendering(cmd);
    measure(timer, craft.rpm != 0. && !behind ? "rotors" : "canopy");
}

void Aircraft::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
                    Image &hdr, Image &depth, bool rearReady) {
    if (!craft.visible) {
        return;
    }
    State params = parameters(eye, craft);
    auto reflected = rearParameters(eye, craft, hdr.extent);
    reflected.ahead.w = float(rearReady);
    std::memcpy(static_cast<uint8_t *>(rearCamera.ptr) + frame * rearStride, &reflected,
                sizeof(reflected));
    if (reflected.centre.w > 0.f) {
        State surface = params;
        surface.engine.w = 2.f;
        beginRear(cmd, rearImage, rearDepth, reflected);
        rear.bind(cmd, frame, &surface);
        if (rearCount && reflected.eye.w > 0.f) {
            vkCmdBindIndexBuffer(cmd, rearIndices.handle, 0, VK_INDEX_TYPE_UINT16);
            vkCmdDrawIndexed(cmd, rearCount, 1, 0, 0, 0);
            vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, pilotEnd - endRotors, 1, endRotors, 0, 0);
        } else {
            vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
            opaque(cmd, pilotEnd, true);
        }
        rearSpectacles.bind(cmd, frame, &surface);
        vkCmdDrawIndexed(cmd, lensCount, 1, end, 0, 0);
        vkCmdEndRendering(cmd);
    }
    if (!rearImage.use.stage || reflected.centre.w > 0.f) {
        rearImage.transition(cmd, sampled);
    }
    beginDrawing(cmd, &hdr, &depth, false);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
    hull.bind(cmd, frame, &params);
    opaque(cmd, craft.cockpit ? exteriorEnd : pilotEnd, craft.rpm != 0.);
    if (opaqueEnd > pilotEnd) {
        auto instruments = params;
        instruments.instruments.x = float(craft.speed);
        panel.bind(cmd, frame, &instruments);
        uint32_t stop = chartVisible ? chartBegin : opaqueEnd;
        vkCmdDrawIndexed(cmd, stop - pilotEnd, 1, pilotEnd, 0, 0);
        if (chartVisible) {
            chartPanel.bind(cmd, frame, &instruments);
            vkCmdDrawIndexed(cmd, opaqueEnd - chartBegin, 1, chartBegin, 0, 0);
        }
    }
    if (!craft.cockpit) {
        spectacles.bind(cmd, frame, &params);
        vkCmdDrawIndexed(cmd, lensCount, 1, end, 0, 0);
    }
    // Both layers transmit light. From aft, the glazing is in front
    // of the running propellers. Looking aft reverses that order.
    bool behind = dot(eye.eye - craft.centre, craft.axes.forward) < 1.6;
    if (craft.rpm != 0. && behind) {
        rotorView.draw(cmd, frame, &params, hdr.extent.height);
    }
    wires.bind(cmd, frame, &params);
    vkCmdDrawIndexed(cmd, wyvern::riggingIndices, 1, opaqueEnd, 0, 0);
    uint32_t firstGlass = opaqueEnd + wyvern::riggingIndices;
    canopy.bind(cmd, frame, &params);
    vkCmdDrawIndexed(cmd, end - firstGlass, 1, firstGlass, 0, 0);
    if (craft.rpm != 0. && !behind) {
        rotorView.draw(cmd, frame, &params, hdr.extent.height);
    }
    vkCmdEndRendering(cmd);
}
} // namespace fly
