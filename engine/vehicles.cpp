#include "vehicles.hpp"
#include "sun_field.hpp"
#include <cstring>

namespace fly {
namespace {
struct Vertex {
    F4 point, normal;
};

struct Pose {
    F4 origin, right, forward, up, paint, axles, cabin;
};

struct alignas(256) Fleet {
    Pose poses[Traffic::capacity];
};

// Local coordinates are right, forward and up from the four tyre contacts.
enum Surface { enamel, skirt, panels, window, tyre, rim, lining, chrome };

struct Ring {
    double w, back, front, z, bevel;
    V3 operator[](int i) const {
        double x = w - bevel;
        V3 corners[] = {{-x, back, z},          {x, back, z},         {w, back + bevel, z},
                        {w, front - bevel, z},  {x, front, z},        {-x, front, z},
                        {-w, front - bevel, z}, {-w, back + bevel, z}};
        return corners[i % 8];
    }
};

void buildBody(std::vector<Vertex> &mesh, Vehicle::Body type) {
    const auto &s = Vehicle::size[type];
    auto [w, l, h, belt, base, radius, back, front] = s;
    auto triangle = [&](Surface part, V3 a, V3 b, V3 c) {
        V3 n = unit(cross(b - a, c - a));
        for (auto v : {a, b, c})
            mesh.push_back({pack(v, part), pack(n)});
    };
    auto quad = [&](Surface part, V3 a, V3 b, V3 c, V3 d) {
        triangle(part, a, b, c);
        triangle(part, a, c, d);
    };
    auto join = [&](Surface part, Ring a, Ring b) {
        for (int i = 0; i < 8; ++i) {
            auto face =
                part == window && (i % 2 || (i == 0 && type >= Vehicle::compact)) ? enamel : part;
            quad(face, a[i], a[i + 1], b[i + 1], b[i]);
        }
    };
    auto lid = [&](Surface part, Ring a, double crown) {
        for (int i = 0; i < 8; ++i)
            triangle(part, a[i], a[i + 1], {0, (a.front + a.back) * .5, a.z + crown});
    };
    Ring sill{w - .065, -l + .085, l - .085, radius * .68, .19};
    Ring bumper{w, -l, l, radius + .032, .166};
    Ring shoulder{w - .014, -l + .044, l - .061, belt - .092, .15};
    Ring hood{w - .102, -l + .121, l - .186, belt, .14};
    join(skirt, sill, bumper);
    join(panels, bumper, shoulder);
    join(panels, shoulder, hood);
    lid(enamel, hood, 0);
    bool van = type >= Vehicle::compact;
    Ring waist{w - .111, back, front, belt - .012, .075};
    double rearInset = van ? .10 : type == Vehicle::sedan ? .60 : .15;
    double frontInset = van ? .71 : type == Vehicle::sedan ? .77 : .49;
    Ring rail{w - (van ? .156 : .243), back + rearInset, front - frontInset, h - .092, .073};
    Ring roof{rail.w - .08, rail.back + .082, rail.front - .09, h - .032, .11};
    join(window, waist, rail);
    join(enamel, rail, roof);
    lid(enamel, roof, .032);
    if (type == Vehicle::pickup)
        lid(lining, {w - .18, -l + .22, back - .08, belt + .018, .06}, 0);
    // Undertray and recessed dark wheel wells behind the arches.
    Ring under{w - .265, -l + .24, l - .24, radius * .72, .11};
    join(lining, under, {under.w, under.back, under.front, belt - .07, .11});
    for (int i = 0; i < 8; ++i)
        triangle(lining, under[i + 1], under[i], {0, 0, under.z});
    for (double side : {-1., 1.}) {
        V3 m{side * (w - .045), front - .31, belt + .15};
        V3 x{.158, 0, 0}, y{0, .073, 0}, z{0, 0, .071};
        quad(chrome, m - x - y - z, m + x - y - z, m + x - y + z, m - x - y + z);
        quad(skirt, m + x + y - z, m - x + y - z, m - x + y + z, m + x + y + z);
        quad(enamel, m - x - y + z, m + x - y + z, m + x + y + z, m - x + y + z);
        quad(skirt, m - x + y - z, m + x + y - z, m + x - y - z, m - x - y - z);
        quad(skirt, m + side * x - side * y - z, m + side * x + side * y - z,
             m + side * x + side * y + z, m + side * x - side * y + z);
        for (double axle : {-base, base}) {
            V3 centre{side * (w - .016), axle, radius};
            V3 inset{side * .204, 0, 0};
            auto edge = [&](int i) {
                double a = 2 * pi * i * side / 20;
                return centre + radius * V3{0, std::cos(a), std::sin(a)};
            };
            for (int i = 0; i < 20; ++i) {
                V3 a = edge(i), b = edge(i + 1);
                triangle(rim, centre, a, b);
                quad(tyre, a, a - inset, b - inset, b);
                triangle(tyre, centre - inset, b - inset, a - inset);
            }
        }
    }
}
} // namespace

void Vehicles::create(const Gpu &gpu, Binding scene, VkFormat color, const Image &depth,
                      const SunField &sun) {
    std::vector<Vertex> mesh;
    for (int type = 0; type < Vehicle::types; ++type) {
        buildBody(mesh, Vehicle::Body(type));
        first[type + 1] = mesh.size();
    }
    bodies.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, mesh.data(),
                  mesh.size() * sizeof(Vertex));
    instances.create(gpu, sizeof(Fleet) * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto poses = slot(2, storage(instances, sizeof(Fleet)));
    auto light = slot(7, texture(sun.surface, gpu.nearest));
    opaque.graphics(gpu, "traffic.vert", "traffic.frag", {color, depth.format},
                    {scene, storage(bodies), poses, light,
                     slot(8, texture(sun.directory, gpu.nearest)),
                     slot(9, texture(sun.tiles, gpu.nearest))});
    shadows.graphics(gpu, "traffic_shadow.vert", "traffic_shadow.frag",
                     {.color = color,
                      .depth = VK_FORMAT_UNDEFINED,
                      .cull = VK_CULL_MODE_FRONT_BIT,
                      .writeDepth = false,
                      .blend = true,
                      .accumulateCoverage = true},
                     {scene, poses, slot(6, texture(depth, gpu.nearest)), light});
}

void Vehicles::draw(VkCommandBuffer cmd, uint32_t frame, Point eye, const Lens &lens,
                    double seconds, const HeightMesh &ground, std::span<const RoadSpan> decks) {
    std::array<Vehicle, Traffic::capacity> visible;
    size_t n = 0;
    auto consider = [&](const Vehicle &car) {
        V3 r = car.origin - eye;
        double z = dot(r, lens.forward.xyz());
        // Pad the frustum for the furthest projected corner of the roof.
        if (z < -12. || std::abs(dot(r, lens.right.xyz())) > (z + 12.) * lens.right.w + 13. ||
            std::abs(dot(r, lens.up.xyz())) > (z + 12.) * lens.up.w + 13.)
            return;
        visible[n++] = car;
    };
    for (auto &lane : traffic.lanes)
        for (int i = 0; i < traffic.perLane; ++i)
            if (auto car = traffic.sample(lane, i, seconds, ground, decks))
                consider(*car);
    size_t moving = n;
    for (const auto &car : traffic.parked())
        consider(car);
    count = 0;
    if (!n)
        return;
    Fleet fleet;
    opaque.bind(cmd, frame);
    for (int type = 0; type < Vehicle::types; ++type) {
        auto &s = Vehicle::size[type];
        uint32_t base = count;
        for (size_t j = 0; j < n; ++j) {
            auto &v = visible[j];
            if (v.type != type)
                continue;
            fleet.poses[count++] = {pack(v.origin - eye, v.twist),
                                    pack(v.axes.right, s.halfWidth),
                                    pack(v.axes.forward, s.halfLength),
                                    pack(v.axes.up, s.height),
                                    pack(v.paint, type),
                                    pack({s.halfBase, s.radius, v.roll}, s.belt),
                                    pack({s.cabinBack, s.cabinFront, double(v.crewCab)}, j >= moving)};
        }
        if (count > base)
            vkCmdDraw(cmd, first[type + 1] - first[type], count - base, first[type], base);
    }
    std::memcpy(static_cast<char *>(instances.ptr) + frame * sizeof(Fleet), fleet.poses,
                count * sizeof(Pose));
}

void Vehicles::shade(VkCommandBuffer cmd, uint32_t frame, Image &hdr) const {
    if (!count)
        return;
    beginDrawing(cmd, &hdr, nullptr, false);
    shadows.bind(cmd, frame);
    vkCmdDraw(cmd, 36, count, 0, 0);
    vkCmdEndRendering(cmd);
}
} // namespace fly
