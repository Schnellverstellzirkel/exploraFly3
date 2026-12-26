#include "aircraft.hpp"
#include "wyvern.hpp"
#include "flight.hpp"
#include "lettering.hpp"
#include "cockpit_faces.hpp"
#include "stencil.hpp"
#include "aircraftlight.hpp"

namespace fly {
namespace {
struct State {
    F4 origin, x, y, z, controls, rotors, instruments, engine;
};

static_assert(sizeof(State) == 128);
} // namespace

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
            a.lever};
}

Camera cockpitCamera(const Airframe &a, double verticalFov) {
    Rotation glance = spin(-east * rad(6.5));
    return {a.location + a.pose * wyvern::eye, (a.pose * glance).axes(), verticalFov, .035};
}

void Aircraft::create(const Gpu &gpu, Binding scene, const Image &sky, const Image &shadow,
                      const Image &cloudShade, const Image &paint, const Image &surround) {
    auto mesh = wyvern::build();
    exteriorEnd = mesh.hull;
    pilotEnd = mesh.pilot;
    opaqueEnd = mesh.inside;
    end = mesh.transparent;
    beginRotors = mesh.beginRotors;
    endRotors = mesh.endRotors;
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
    map.create(gpu, {1536, 1536}, VK_FORMAT_D16_UNORM,
               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    rotorView.create(gpu, mesh, scene, sky, shadow, map, cloudShade, surround);
    caster.graphics(gpu, "wyvern.vert", nullptr, {.depth = map.format, .cull = VK_CULL_MODE_NONE},
                    {scene, vertices}, sizeof(State));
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
                     slot(11, texture(scales, gpu.linear))};
    Raster mode{VK_FORMAT_R16G16B16A16_SFLOAT};
    hull.graphics(gpu, "wyvern.vert", "wyvern.frag", mode, bindings, sizeof(State));
    panel.graphics(gpu, "wyvern.vert", "cockpit.frag", mode, bindings, sizeof(State));
    mode.cull = VK_CULL_MODE_NONE;
    mode.writeDepth = false;
    mode.blend = true;
    canopy.graphics(gpu, "wyvern.vert", "glazing.frag", mode, bindings, sizeof(State));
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
        {float(craft.speed), float(craft.altitude), float(craft.load), float(craft.climb)},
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

void Aircraft::cast(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft) {
    if (craft.visible) {
        State params = parameters(eye, craft);
        params.engine.w = 1;
        beginDrawing(cmd, nullptr, &map, true);
        vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
        caster.bind(cmd, frame, &params);
        opaque(cmd, craft.cockpit ? exteriorEnd : opaqueEnd, craft.rpm != 0.);
        if (craft.cockpit) {
            vkCmdDrawIndexed(cmd, opaqueEnd - pilotEnd, 1, pilotEnd, 0, 0);
        }
        if (craft.rpm != 0.) {
            rotorView.cast(cmd, frame, &params);
        }
        vkCmdEndRendering(cmd);
    }
    if (!map.use.stage || craft.visible) {
        map.transition(cmd, sampled);
    }
}

void Aircraft::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &eye, const AirView &craft,
                    Image &hdr, Image &depth) {
    if (!craft.visible) {
        return;
    }
    State params = parameters(eye, craft);
    beginDrawing(cmd, &hdr, &depth, false);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT32);
    hull.bind(cmd, frame, &params);
    opaque(cmd, craft.cockpit ? exteriorEnd : pilotEnd, craft.rpm != 0.);
    if (opaqueEnd > pilotEnd) {
        panel.bind(cmd, frame, &params);
        vkCmdDrawIndexed(cmd, opaqueEnd - pilotEnd, 1, pilotEnd, 0, 0);
    }
    // Both layers transmit light. From aft, the glazing is in front
    // of the running propellers. Looking aft reverses that order.
    bool behind = dot(eye.eye - craft.centre, craft.axes.forward) < 1.6;
    if (craft.rpm != 0. && behind) {
        rotorView.draw(cmd, frame, &params, hdr.extent.height);
    }
    canopy.bind(cmd, frame, &params);
    vkCmdDrawIndexed(cmd, end - opaqueEnd, 1, opaqueEnd, 0, 0);
    if (craft.rpm != 0. && !behind) {
        rotorView.draw(cmd, frame, &params, hdr.extent.height);
    }
    vkCmdEndRendering(cmd);
}
} // namespace fly
