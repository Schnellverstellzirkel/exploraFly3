#include "seat_fabric.hpp"
#include "aircraftlight.hpp"
#include "cockpit.hpp"
#include "frames.hpp"
#include "eyewear.hpp"
#include "scene.hpp"
#include "lettering.hpp"
#include "material.hpp"
#include "mount.hpp"
#include "png.hpp"
#include "sky.hpp"
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace fly;
using namespace fly::wyvern;

namespace {
// Standalone material and fill-cost view. Same scene layout, shader
// modules, HDR attachment format and letter atlas as the aircraft pass.
using Data = Uniforms;

struct State {
    F4 origin, x, y, z, controls, rotors, instruments, engine;
};

enum class Occupant { none, pilot, seated };

struct View {
    const char *name;
    V3 target;
    double heading, elevation, range, fov;
    Occupant occupant = Occupant::none;
    double roll = 0, cx = 640, cy = 480, nearPlane = .035;
};

constexpr View mounted(const char *name, Mount id, double pan = 0, double tilt = 0) {
    auto rig = mount(id);
    auto occupant = id == Mount::cockpit ? Occupant::seated : Occupant::pilot;
    return {name,
            rig.position,
            rig.yaw * 180 / pi + pan,
            rig.pitch * 180 / pi + tilt,
            0,
            65,
            occupant,
            0.,
            640.,
            480.,
            rig.nearPlane};
}

View eyewearView(const char *name, double heading, double elevation) {
    auto field = eyewear::field(1280. / 960.);
    auto camera = eyewear::view(AirView{}, field, rad(heading), rad(elevation + 6.5));
    return {name,
            camera.eye - Point{},
            heading,
            elevation,
            0.,
            field * 180. / pi,
            Occupant::seated,
            0.,
            640.,
            480.,
            camera.nearPlane};
}

const View views[]{{"quarter", {0, -.309, 1.005}, -142, -10, 2.50, 32},
                   {"rear", {0, -.340, 1.035}, 35, -13, 2.45, 32},
                   {"head", {0, -.501, 1.490}, -112, -22, .70, 32},
                   {"thigh", {.015, -.129, .803}, -134, -23, .87, 34},
                   {"occupied", {0, -.344, 1.293}, 102, -14, 1.62, 31, Occupant::pilot},
                   mounted("cockpit", Mount::cockpit),
                   mounted("glance", Mount::cockpit, 66, -57),
                   mounted("seat", Mount::cockpit, 180, 6.5),
                   mounted("seat-side", Mount::cockpit, 140, -1.5),
                   {"lap", eye, -38, -62, 0, 52, Occupant::seated},
                   eyewearView("specs-seat", 180, 0),
                   eyewearView("specs-edge", -150, -12),
                   eyewearView("specs-rim", -160, 17),
                   eyewearView("specs-strap", -156, -42),
                   eyewearView("specs-side", 147, -5),
                   mounted("fin", Mount::fin),
                   mounted("wing", Mount::port),
                   {"external", {0, -.55, 0}, 128, -11, 22, 25, Occupant::pilot},
                   // Same pixel coordinates as the unmodified page rendered
                   // at 1440 px high. Diagnostic only, see fit.py.
                   {"plate",
                    {0, -.320, 1.},
                    169.46960,
                    2.97584,
                    50.,
                    1.933050,
                    Occupant::none,
                    -2.20350,
                    452.75409,
                    441.75666},
                   // Ch. 3 Fig. 7 is in the lower half. Row 384 on the 1320 px
                   // reference becomes row zero in this 960 px inspection view.
                   {"barostat",
                    {0, -.500, 1.490},
                    -90.788,
                    28.,
                    50.,
                    .904564,
                    Occupant::none,
                    5.26125,
                    558.05994,
                    475.65023}};

constexpr VkExtent2D extent{1280, 960};
constexpr VkDeviceSize stride = 1024;
static_assert(sizeof(Data) <= stride && sizeof(State) == 128);

struct Cost {
    std::array<double, 161> us[2]{};

    void show(const char *view, const char *what) {
        for (auto &set : us) {
            std::sort(set.begin(), set.end());
        }
        auto &off = us[0], &on = us[1];
        std::printf("%-10s %-6s | control %.2f / %.2f / %.2f us | seat %.2f / %.2f / %.2f us | "
                    "delta median %.2f us\n",
                    view, what, off[80], off[152], off[158], on[80], on[152], on[158],
                    on[80] - off[80]);
    }
};

void study(Gpu &gpu, const std::string &path, bool benchmark, bool occupied) {
    Builder mesh;
    seatInterior(mesh);
    uint32_t count = mesh.indices.size();
    if (occupied) {
        mesh.crew();
        mesh.hull = mesh.indices.size();
        mesh.aviator();
    }
    mesh.inside = mesh.indices.size();
    Sky sky;
    sky.create(gpu);
    Buffer uniforms, geometry, capture;
    uniforms.create(gpu, framesInFlight * stride, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto scene = uniform(uniforms, stride);
    VkDeviceSize offset = mesh.vertices.size() * sizeof(Vertex);
    // Bake the two meshes separately. Removing the pilot in the draw
    // alone would leave the pilot's occlusion on an otherwise empty seat.
    uploadAircraftLight(gpu, mesh, geometry);
    auto vertices = storage(geometry);
    vertices.buffer.range = offset;
    capture.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                   true);
    Image hdr, depth, final, empty, letters, map, paint, neutral, hides, focus, scales;
    uploadSeatFinish(gpu, hides);
    hdr.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                   VK_IMAGE_USAGE_SAMPLED_BIT);
    depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    final.create(gpu, extent, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    map.create(gpu, {1536, 1536}, VK_FORMAT_D16_UNORM,
               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    focus.create(gpu, {2048, 2048}, map.format,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    uint32_t clear = 0;
    empty.upload(gpu, {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, &clear, 4);
    loadMaterial(gpu, paint, "assets/enamel.mat.zst");
    // Isolate from the world. The neutral background also supplies the
    // reflection field while the actual sky lights the geometry.
    constexpr VkClearColorValue background{{.024f, .026f, .027f, 1.f}};
    neutral.upload(gpu, {1, 1}, VK_FORMAT_R32G32B32A32_SFLOAT, &background, sizeof(background));
    Lettering atlas;
    letters.upload(gpu, {atlas.width, atlas.width}, VK_FORMAT_R8G8B8A8_UNORM, atlas.atlas.data(),
                   atlas.atlas.size() * sizeof(Lettering::Ink), atlas.levels);
    Faces faces(atlas);
    scales.upload(gpu, {faces.width, faces.height}, VK_FORMAT_R8G8B8A8_UNORM, faces.atlas.data(),
                  faces.atlas.size(), faces.levels);
    auto quiet = texture(empty, gpu.repeat);
    auto bindings = {scene,
                     vertices,
                     texture(sky.view, gpu.linear),
                     quiet,
                     texture(map, gpu.nearest),
                     quiet,
                     texture(letters, gpu.linear),
                     texture(paint, gpu.repeat),
                     texture(neutral, gpu.linear),
                     slot(9, quiet),
                     slot(10, texture(hides, gpu.repeat)),
                     slot(11, texture(scales, gpu.linear)),
                     slot(12, scene),
                     slot(13, quiet),
                     slot(14, texture(focus, gpu.nearest))};
    Pass seatPass, pilotPass, cast, print;
    cast.graphics(gpu, "wyvern.vert", nullptr, {.depth = map.format, .cull = VK_CULL_MODE_NONE},
                  {scene, vertices}, sizeof(State));
    seatPass.graphics(gpu, "panel.vert", "panel.frag", {hdr.format}, bindings, sizeof(State));
    pilotPass.graphics(gpu, "wyvern.vert", "wyvern.frag", {hdr.format}, bindings, sizeof(State));
    print.compute(gpu, "print.comp", {scene, texture(hdr, gpu.linear), output(final)});
    Frame frame;
    frame.create(gpu, 0);
    if (benchmark && !frame.queries) {
        throw std::runtime_error("No GPU timer");
    }
    for (auto view : views) {
        if (auto key = std::getenv("SEAT_VIEW"); key && std::string_view(key) != view.name) {
            continue;
        }
        if ((view.occupant != Occupant::none) != occupied) {
            continue;
        }
        bool seated = view.occupant == Occupant::seated;
        uint32_t end = seated ? mesh.hull : mesh.inside;
        Camera camera;
        camera.axes = orientation(rad(view.heading), rad(view.elevation), rad(view.roll));
        camera.offsetX = 1. - 2. * view.cx / extent.width;
        camera.offsetY = 1. - 2. * view.cy / extent.height;
        V3 eyeOffset = view.target - camera.axes.forward * view.range;
        camera.eye = Point{0, 0, 950} + eyeOffset;
        camera.verticalFov = rad(view.fov);
        camera.nearPlane = view.nearPlane;
        V3 sun = orientation(rad(57), rad(42)).forward;
        Data data{};
        data.sky = sky.frame(camera, double(extent.width) / extent.height, {sun, 12.});
        data.grid.anchor = {0, 0, 1.f, 1.f};
        data.grid.eye = {0, 0, float(camera.eye.z), 10.f};
        data.wingCentre = pack(-eyeOffset, 1.);
        V3 r = unit(cross(zenith, sun));
        constexpr double inv = 1. / 15.75;
        data.lightX = pack(r * inv, inv);
        data.lightY = pack(cross(sun, r) * -inv);
        std::memcpy(uniforms.ptr, &data, sizeof(data));
        State state{pack(-eyeOffset, seated ? 1.5 : -1.5), pack(east), pack(north), pack(zenith)};
        auto cmd = gpu.begin();
        sky.draw(cmd, data.sky);
        auto shadow = [&](VkCommandBuffer c, bool present) {
            auto caster = [&](Image &target, float projection) {
                state.engine.w = projection;
                beginDrawing(c, nullptr, &target, true);
                vkCmdBindIndexBuffer(c, geometry.handle, offset, VK_INDEX_TYPE_UINT32);
                cast.bind(c, 0, &state);
                uint32_t first = present ? 0 : count;
                vkCmdDrawIndexed(c, end - first, 1, first, 0, 0);
                vkCmdEndRendering(c);
                target.transition(c, sampled);
            };
            caster(map, 1);
            if (seated) {
                caster(focus, 3);
            } else if (!focus.use.stage) {
                focus.transition(c, sampled);
            }
            state.engine.w = 0;
        };
        shadow(cmd, true);
        hdr.transition(cmd, copyTo);
        vkCmdClearColorImage(cmd, hdr.handle, copyTo.layout, &background, 1, &hdr.range);
        gpu.finish(cmd);
        auto draw = [&](VkCommandBuffer c, bool present) {
            beginDrawing(c, &hdr, &depth, true);
            vkCmdBindIndexBuffer(c, geometry.handle, offset, VK_INDEX_TYPE_UINT32);
            if (occupied) {
                pilotPass.bind(c, 0, &state);
                vkCmdDrawIndexed(c, end - count, 1, count, 0, 0);
            }
            seatPass.bind(c, 0, &state);
            vkCmdDrawIndexed(c, present ? count : 0, 1, 0, 0, 0);
            vkCmdEndRendering(c);
        };
        cmd = gpu.begin();
        draw(cmd, true);
        hdr.transition(cmd, sampled);
        final.transition(cmd, storeOnly);
        print.bind(cmd, 0);
        vkCmdDispatch(cmd, (extent.width + 7) / 8, (extent.height + 7) / 8, 1);
        final.readback(cmd, capture);
        gpu.finish(cmd);
        if (!benchmark) {
            savePng((path + "/" + view.name + ".png").c_str(), extent, capture);
            continue;
        }

        // Alternate the full draw and the identical zero-index control.
        // Leave the pilot and depth clear present in both cases.
        Cost caster, colour, total;
        for (int i = -40; i < int(total.us[0].size()); ++i) {
            for (int j = 0; j < 2; ++j) {
                int enabled = (i + j) & 1;
                cmd = frame.begin();
                shadow(cmd, enabled);
                frame.mark("cast");
                draw(cmd, enabled);
                frame.mark("draw");
                frame.submit();
                frame.wait();
                if (i >= 0) {
                    caster.us[enabled][i] = frame.report.ms[0] * 1000.;
                    colour.us[enabled][i] = frame.report.ms[1] * 1000.;
                    total.us[enabled][i] = frame.report.total * 1000.;
                }
            }
        }
        caster.show(view.name, "cast");
        colour.show(view.name, "colour");
        total.show(view.name, "total");
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("Supply an existing directory for PNG diagnostics");
    }
    Gpu gpu;
    gpu.open();
    std::printf("%s | %ux%u\n", gpu.properties.deviceName, extent.width, extent.height);
    for (bool occupied : {false, true}) {
        study(gpu, argv[1], argc > 2, occupied);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
