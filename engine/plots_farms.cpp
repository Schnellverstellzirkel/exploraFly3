#include "plots_farms.hpp"
#include <stdexcept>

namespace fly::plots {
namespace {
enum Material : unsigned { timber, endGrain, insulator, pin, zinc, latch, hinge, film };

struct Vertex {
    float x, y, z;
    uint32_t normal;
};

struct Templates {
    std::vector<Vertex> corners;
    std::vector<uint16_t> indices;

    uint16_t vertex(V3 p, V3 n, Material m) {
        auto pack = [](double x) { return uint32_t(uint8_t(std::lround(127. * x))); };
        if (corners.size() >= 65536) {
            throw std::runtime_error("Farm geometry overflow");
        }
        uint32_t normal = pack(n.x) | (pack(n.y) << 8) | (pack(n.z) << 16) | (uint32_t(m) << 24);
        corners.push_back({float(p.x), float(p.y), float(p.z), normal});
        return uint16_t(corners.size() - 1);
    }

    void triangle(uint16_t a, uint16_t b, uint16_t c) { indices.insert(indices.end(), {a, b, c}); }

    void shell(uint16_t lo, uint16_t hi, int count) {
        for (int i = 0; i < count; ++i) {
            int j = (i + 1) % count;
            triangle(lo + i, lo + j, hi + j);
            triangle(lo + i, hi + j, hi + i);
        }
    }

    static V3 radial(int i, int n, V3 u = east, V3 v = north) {
        double a = i * (2. * pi / n);
        return u * std::cos(a) + v * std::sin(a);
    }

    void tube(V3 a, V3 b, double radius, Material m, int n = 8) {
        auto t = unit(b - a), u = unit(cross(t, std::abs(t.z) < .88 ? zenith : east)),
             v = cross(t, u);
        uint16_t start = uint16_t(corners.size());
        for (V3 end : {a, b}) {
            for (int i = 0; i < n; ++i) {
                auto d = radial(i, n, u, v);
                vertex(end + d * radius, d, m);
            }
        }
        shell(start, start + n, n);
        for (int k = 0; k < 2; k++) {
            uint16_t offset = uint16_t(corners.size());
            for (int i = 0; i < n; ++i) {
                auto d = radial(i, n, u, v);
                vertex((k ? b : a) + d * radius, k ? t : -t, m);
            }
            for (int i = 1; i < n - 1; ++i) {
                triangle(offset, offset + i + 1 - k, offset + i + k);
            }
        }
    }

    void post(bool detailed) {
        int n = detailed ? 12 : 7;
        auto ring = [&](double z, double r, double tilt, Material material) {
            uint16_t first = uint16_t(corners.size());
            for (int i = 0; i < n; ++i) {
                auto p = radial(i, n);
                auto normal = material == endGrain ? zenith : unit(p + zenith * tilt);
                double uneven = (1. + .018 * std::sin(5. * i));
                vertex(p * (r * uneven) + zenith * (z + (z > 1. ? .003 * p.x : 0.)), normal,
                       material);
            }
            return first;
        };
        auto a = ring(-.54, .043, 0., timber), b = ring(1.164, .039, 0., timber);
        shell(a, b, n);
        if (detailed) {
            auto c = ring(1.18, .034, 1.3, timber);
            shell(b, c, n);
        }
        auto top = ring(detailed ? 1.18 : 1.164, detailed ? .034 : .039, 0., endGrain);
        for (int i = 1; i < n - 1; ++i) {
            triangle(top, top + i, top + i + 1);
        }
        if (!detailed) {
            return;
        }
        // Bolt in the wood, two dielectric shoulders and a recessed
        // live strand. The shader adds the measured pole radius.
        for (double z : {.60, 1.}) {
            tube({0, -.013, z}, {0, .033, z}, .007, pin, 6);
            tube({0, .012, z}, {0, .030, z}, .022, insulator, 7);
            tube({0, .030, z}, {0, .046, z}, .014, insulator, 7);
            tube({0, .046, z}, {0, .053, z}, .023, insulator, 7);
        }
    }

    void gate() {
        // A five-bar tube leaf. The hinge hardware retains its own
        // coordinate frame when the leaf is secured open.
        constexpr double span = 4.22;
        for (double z : {0., .20, .43, .72, 1.1}) {
            tube({0, 0, z}, {span, 0, z}, .0215, zinc, 10);
        }
        for (double x : {0., span * .5, span}) {
            tube({x, 0, -.0215}, {x, 0, 1.1215}, .0215, zinc, 10);
        }
        tube({.016, .031, .023}, {span - .016, .031, 1.078}, .0165, zinc);
        for (double z : {.11, .96}) {
            tube({-.078, 0, z}, {0, 0, z}, .016, hinge);
            tube({0, 0, z - .072}, {0, 0, z + .072}, .026, hinge, 10);
            tube({0, 0, z - .043}, {.087, 0, z - .043}, .023, latch);
        }
        tube({span - .326, -.031, .825}, {span + .038, -.031, .825}, .013, latch);
        tube({span - .26, -.031, .825}, {span - .26, -.031, .928}, .013, latch);
        for (double x : {span - .225, span - .065}) {
            tube({x, -.031, .825}, {x + .045, -.031, .825}, .022, zinc);
            tube({x, -.031, .825}, {x, 0, .72}, .012, latch);
        }
    }

    void bale(bool detailed) {
        struct Profile {
            double z, r, slope;
        };

        constexpr std::array<Profile, 12> bands{{{-.055, .83, 0.},
                                                 {.008, .929, -.57},
                                                 {.053, .989, -.22},
                                                 {.174, 1., -.01},
                                                 {.33, .995, .02},
                                                 {.571, .991, -.015},
                                                 {.788, 1., 0.},
                                                 {.928, .987, .19},
                                                 {.966, .923, .86},
                                                 {.985, .77, 4.2},
                                                 {.993, .51, 12.},
                                                 {.999, .25, 28.}}};
        uint16_t previous = 0;
        int n = detailed ? 36 : 14;
        for (size_t k = 0; k < bands.size(); ++k) {
            if (!detailed && k != 0 && k != 2 && k != 6 && k != 8 && k != 10) {
                continue;
            }
            auto [z, r, slope] = bands[k];
            auto first = uint16_t(corners.size());
            for (int i = 0; i < n; ++i) {
                auto d = radial(i, n);
                vertex(d * r + zenith * z, unit(d + zenith * slope), film);
            }
            if (k) {
                shell(previous, first, n);
            }
            previous = first;
        }
        auto middle = vertex(zenith, zenith, film);
        for (int i = 0; i < n; ++i) {
            triangle(previous + i, previous + (i + 1) % n, middle);
        }
    }

    template <class Make> Farms::Range append(Make make) {
        uint32_t start = uint32_t(indices.size());
        make();
        return {start, uint32_t(indices.size() - start)};
    }

    void assemble(Farms &owner) {
        owner.model[Farms::wood] = append([&] { post(true); });
        owner.model[Farms::stake] = append([&] { post(false); });
        owner.model[Farms::rail] = append([&] { gate(); });
        owner.model[Farms::wrap] = append([&] { bale(true); });
        owner.model[Farms::roll] = append([&] { bale(false); });
        owner.model[Farms::strut] = append([&] { tube({0, 0, -.26}, {0, 0, 1.}, .038, timber); });
        owner.box = append([&] {
            indices.insert(indices.end(), {2, 3, 1, 2, 1, 0, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                                           1, 3, 7, 1, 7, 5, 3, 2, 6, 3, 6, 7, 2, 0, 4, 2, 4, 6});
        });
        owner.ribbon = append([&] {
            for (uint16_t k = 0; k < 9 * 4; k += 4) {
                triangle(k, k + 1, k + 3);
                triangle(k, k + 3, k + 2);
            }
        });
        if (indices.size() % 2) {
            indices.push_back(0);
        }
    }
};
} // namespace

void Farms::create(const Gpu &gpu, const Terrain &field, const ContactLakes &lakes, Binding scene,
                   const Image &shadow, const Image &cloudShade, const Image &scatter,
                   const Image &through, const Image &cloudLayer, const Image &depth,
                   const char *path) {
    place(field, lakes, path);
    if (objects.empty()) {
        return;
    }
    Templates geometryData;
    geometryData.assemble(*this);
    firstIndex = geometryData.corners.size() * sizeof(Vertex);
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    geometryData.corners.data(), firstIndex, geometryData.indices.data(),
                    geometryData.indices.size() * sizeof(uint16_t));
    auto alignment = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride = (objects.size() * sizeof(Record) + alignment - 1) & ~(alignment - 1);
    records.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto mesh = storage(geometry);
    mesh.buffer.range = firstIndex;
    auto poses = storage(records, stride);
    constexpr VkFormat color = VK_FORMAT_R16G16B16A16_SFLOAT;
    auto ground = texture(shadow, gpu.repeat);
    auto shadeAtlas = texture(cloudShade, gpu.repeat);
    auto fog = texture(scatter, gpu.linear), transmission = texture(through, gpu.linear);
    auto cloud = texture(cloudLayer, gpu.linear);
    shade.graphics(
        gpu, "plots_contact.vert", "plots_contact.frag",
        {color, VK_FORMAT_UNDEFINED, VK_CULL_MODE_FRONT_BIT, false, true},
        {scene, poses, texture(depth, gpu.nearest), ground, shadeAtlas, fog, transmission, cloud},
        sizeof(F4));
    solids.graphics(gpu, "plots_solid.vert", "plots_solid.frag", {color},
                    {scene, poses, mesh, ground, shadeAtlas, fog, transmission, cloud}, sizeof(F4));
    strands.graphics(gpu, "plots_strand.vert", "plots_strand.frag",
                     {color, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE, false, true},
                     {scene, poses, slot(3, ground), slot(4, shadeAtlas), slot(5, fog),
                      slot(6, transmission), slot(7, cloud)},
                     sizeof(F4));
}

uint32_t Farms::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                     Image &depth) {
    if (bounds.empty()) {
        return 0;
    }
    auto size = hdr.extent;
    auto dst = reinterpret_cast<Record *>(static_cast<char *>(records.ptr) + stride * frame);
    auto n = packVisible(camera, size, dst);
    if (!n) {
        return 0;
    }
    F4 pixel{1.f / size.width, 1.f / size.height,
             float(2. * std::tan(camera.verticalFov * .5) / size.height), 0.f};
    vkCmdBindIndexBuffer(cmd, geometry.handle, firstIndex, VK_INDEX_TYPE_UINT16);
    if (depth.use.layout != sampled.layout) {
        depth.transition(cmd, sampled);
    }
    beginDrawing(cmd, &hdr, nullptr, false);
    shade.bind(cmd, frame, &pixel);
    vkCmdDrawIndexed(cmd, box.count, n, box.start, 0, 0);
    vkCmdEndRendering(cmd);

    beginDrawing(cmd, &hdr, &depth, false);
    if (visible[thinPost].start) {
        solids.bind(cmd, frame, &pixel);
        for (unsigned b = 0; b < thinPost; ++b) {
            auto list = visible[b];
            if (list.count) {
                vkCmdDrawIndexed(cmd, model[b].count, list.count, model[b].start, 0, list.start);
            }
        }
    }
    auto lines = [&](Range list, unsigned segments) {
        if (!list.count) {
            return;
        }
        pixel.w = float(segments);
        strands.bind(cmd, frame, &pixel);
        vkCmdDrawIndexed(cmd, 6 * segments, list.count, ribbon.start, 0, list.start);
    };
    lines({0, visible[wood].count + visible[stake].count}, 6);
    lines(visible[thinPost], 3);
    lines(visible[thinGate], 9);
    lines(visible[thinBrace], 1);
    vkCmdEndRendering(cmd);
    return n;
}
} // namespace fly::plots
