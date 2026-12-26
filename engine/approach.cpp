#include "approach.hpp"
#include "traveler.hpp"
#include <cstring>

namespace fly {
namespace {
struct alignas(256) ExposureSample {
    Lens lens;
    F4 observer, bodyX, bodyY, bodyZ, sunlight, rotor;
};

static_assert(sizeof(ExposureSample) == 256);
} // namespace

void Approach::create(const Gpu &gpu, CameraPipeline &imager) {
    parameters.create(gpu, sizeof(ExposureSample) * framesInFlight,
                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto vertices = traveler::interior();
    count = vertices.size();
    cockpit.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vertices.data(),
                   vertices.size() * sizeof(vertices.front()));
    depth.create(gpu, imager.hdr.extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    cabin.graphics(gpu, "traveler.vert", "traveler.frag",
                   {imager.hdr.format, depth.format, VK_CULL_MODE_NONE},
                   {uniform(parameters, sizeof(ExposureSample)), storage(cockpit)});
    runway.compute(gpu, "approach.comp",
                   {uniform(parameters, sizeof(ExposureSample)), output(imager.hdr)});
}

ApproachView Approach::sample(double) const {
    ApproachView out;
    out.camera = {{-2.51699219, 41.4416694, 10.7683997},
                  orientation(.121124283, -.024312893, .054539939),
                  2. * std::atan(540. / 1575.),
                  .025};
    out.cabin = {true, true, out.camera.eye, out.camera.axes};
    return out;
}

void Approach::record(Frame &frame, CameraPipeline &imager, const ApproachView &view,
                      double seconds, bool recording) {
    auto cmd = frame.cmd;
    auto slot = frame.index;
    auto size = imager.hdr.extent;
    auto &sensor = imager.optics;
    Light light{unit({-.40, .90, .16}), view.exposure};
    const AirView &craft = view.cabin;
    auto sampledView = sensor.sampling.advance(size, view.camera, craft, light, seconds);
    SkyFrame sky{sampledView.lens(double(size.width) / size.height),
                 pack(light.sun),
                 {},
                 pack({}, light.exposure)};
    sensor.expose(slot, sky, {false, 0, .00031, 0, recording}, seconds, true);
    const auto &axis = craft.axes;
    V3 offset = axis.local(view.camera.eye - craft.centre);
    ExposureSample sampleData{
        sky.lens,
        pack(view.camera.eye - Point{}, seconds),
        pack(axis.right, offset.x),
        pack(axis.forward, offset.y),
        pack(axis.up, offset.z),
        sky.sun,
        pack({view.phase, recording ? view.sweepX : 0., recording ? view.sweepY : 0.},
             view.radiansPerSecond * sky.lens.offset.z)};
    std::memcpy(static_cast<char *>(parameters.ptr) + slot * sizeof(sampleData), &sampleData,
                sizeof(sampleData));
    imager.hdr.transition(cmd, storeOnly);
    runway.bind(cmd, slot);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    frame.mark("airport");
    beginDrawing(cmd, &imager.hdr, &depth, true);
    cabin.bind(cmd, slot);
    vkCmdDraw(cmd, count, 1, 0, 0);
    vkCmdEndRendering(cmd);
    frame.mark("cabin");
    imager.resolve(cmd, slot, true, recording, {}, &frame, Projection::rectified);
}

} // namespace fly
