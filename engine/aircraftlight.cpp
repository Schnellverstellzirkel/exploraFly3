#include "aircraftlight.hpp"
#include "portrait.hpp"
#include "frames.hpp"
#include "aircraftlight_cache.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace fly::wyvern {
namespace {
struct Tri {
    F4 p, q, r;
};

// The same pin and axis as surfaceMotion. Using the full pose keeps
// visibility changes when the inner skins move apart, which a simple
// rotation of the rest-pose moment cannot recover.
struct BrakePose {
    V3 pin, axis;
    double angle;

    explicit BrakePose(unsigned id,double command=1.) {
        double side = id % 2 ? 1. : -1.;
        const auto &h = id < 2 ? brakeUpper : brakeLower;
        pin = {side * h.start, h.y, h.z};
        axis = unit({1., side * h.sweep, side * h.rise});
        angle = rad(id < 2 ? brakeUpperDegrees : brakeLowerDegrees)*command;
    }

    F4 rotation() const { return pack(axis * std::sin(.5 * angle), std::cos(.5 * angle)); }

    F4 point(F4 p) const {
        V3 v = p.xyz() - pin;
        double c = std::cos(angle), s = std::sin(angle);
        return pack(pin + c * v + s * cross(axis, v) + (1. - c) * dot(axis, v) * axis, p.w);
    }
};

struct Bounds {
    F4 lo{1e8, 1e8, 1e8}, hi{-1e8, -1e8, -1e8};

    void add(F4 p) {
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
        hi.z = std::max(hi.z, p.z);
    }
};

// Preorder with a skip link at every node. GPU any-hit uses one index,
// independent of tree depth. Keep coherent neighbouring faces together.
struct Tree {
    std::vector<Tri> faces;
    std::vector<F4> nodes;
    std::vector<uint32_t> ranges;

    void split(uint32_t begin, uint32_t end, unsigned depth = 0) {
        Bounds bounds;
        for (uint32_t i = begin; i < end; ++i) {
            auto &t = faces[i];
            bounds.add(t.p);
            bounds.add(t.q);
            bounds.add(t.r);
        }
        size_t index = nodes.size();
        nodes.push_back(bounds.lo);
        nodes.push_back(bounds.hi);
        if (end - begin <= 6) {
            nodes[index].w = float((begin << 3) | (end - begin));
        } else {
            uint32_t pivot = begin;
            if (depth < 24) {
                auto cut = [&](float F4::*axis) {
                    float middle = 1.5f * (bounds.lo.*axis + bounds.hi.*axis);
                    auto it = std::partition(
                        faces.begin() + begin, faces.begin() + end,
                        [=](const Tri &t) { return t.p.*axis + t.q.*axis + t.r.*axis < middle; });
                    return uint32_t(it - faces.begin());
                };
                auto d = bounds.hi.xyz() - bounds.lo.xyz();
                pivot = d.x >= d.y && d.x >= d.z ? cut(&F4::x)
                        : d.y >= d.z             ? cut(&F4::y)
                                                 : cut(&F4::z);
            }
            if (pivot == begin || pivot == end) {
                pivot = begin + (end - begin) / 2;
            }
            split(begin, pivot, depth + 1);
            split(pivot, end, depth + 1);
        }
        nodes[index + 1].w = float(nodes.size());
    }

    explicit Tree(const Model &mesh, AircraftLight::Params &params) {
        // The shader stores a vertex index or packed leaf identifier in
        // each record's fourth float, exactly up to 24 significant bits.
        if (mesh.vertices.size() > (1u << 24) || mesh.inside / 3 > (1u << 21)) {
            throw std::length_error("Aircraft light mesh exceeds index format");
        }
        BrakePose posed[]{BrakePose(0), BrakePose(1), BrakePose(2), BrakePose(3)};
        BrakePose half[]{BrakePose(0,.5), BrakePose(1,.5), BrakePose(2,.5), BrakePose(3,.5)};
        for (unsigned i = 0; i < 4; i++) {
            params.rotation[i] = posed[i].rotation();
        }
        faces.reserve(mesh.inside / 3 + mesh.inside / 60);
        auto position = [&](uint32_t i) {
            F4 p = mesh.vertices[i].point;
            p.w = float(i + 1u);
            return p;
        };
        std::vector<uint32_t> cursor(mesh.vertices.size(), 0);
        for (uint32_t i = 0; i < mesh.inside; i += 3) {
            auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            // The shutter sweeps the propellers. Their instantaneous
            // silhouette cannot be an occluder in a neutral-pose bake.
            if (mesh.vertices[a].point.w == float(prop)) {
                continue;
            }
            Tri t{position(a), position(b), position(c)};
            if (norm2(cross(t.q.xyz() - t.p.xyz(), t.r.xyz() - t.p.xyz())) < 1e-22) {
                continue;
            }
            // Trace three poses in one tree. The signs in p/q/r tell
            // closed/half/open rays whether the triangle participates.
            // A fixed face belongs to all three poses.
            float part = mesh.vertices[a].param.z;
            if (lighting::airbrake(part)) {
                unsigned index=unsigned(part)-15;
                const BrakePose &mid=half[index],&full=posed[index];
                t.q.w=-t.q.w;
                t.r.w=-t.r.w;
                faces.push_back(t);
                t.p.w=-t.p.w;
                t.q.w=-t.q.w;
                faces.push_back({mid.point(t.p),mid.point(t.q),mid.point(t.r)});
                t.q.w=-t.q.w;
                t.r.w=-t.r.w;
                t={full.point(t.p),full.point(t.q),full.point(t.r)};
                cursor[a]+=2;
                cursor[b]+=2;
                cursor[c]+=2;
            }
            faces.push_back(t);
            ++cursor[a];
            ++cursor[b];
            ++cursor[c];
        }
        if (faces.size() > (1u << 21)) {
            throw std::length_error("Aircraft light mesh exceeds leaf format");
        }
        params.faces = uint32_t(faces.size());
        params.vertices = uint32_t(mesh.vertices.size());
        if (!params.faces) {
            return;
        }
        nodes.reserve(2 * faces.size() + params.vertices / 4 + 2);
        split(0, params.faces);
        params.nodes = uint32_t(nodes.size());

        // Compressed incident-face lists for area-weighted projection.
        ranges.resize(params.vertices + 1 + 3 * params.faces);
        uint32_t ptr = params.vertices + 1;
        for (uint32_t i = 0; i < params.vertices; i++) {
            uint32_t count = cursor[i];
            ranges[i] = cursor[i] = ptr;
            ptr += count;
        }
        ranges[params.vertices] = ptr;
        uint32_t corner = 0;
        for (auto &t : faces) {
            for (auto p : {t.p, t.q, t.r}) {
                ranges[cursor[uint32_t(std::abs(p.w)) - 1u]++] = corner++;
            }
            t.q = pack(t.q.xyz() - t.p.xyz(), t.q.w);
            t.r = pack(t.r.xyz() - t.p.xyz(), t.r.w);
        }
        nodes.resize(nodes.size() + (ranges.size() + 3) / 4);
        std::memcpy(reinterpret_cast<char *>(nodes.data() + params.nodes), ranges.data(),
                    ranges.size() * sizeof(uint32_t));
        params.firstFace = uint32_t(nodes.size());
    }
};

void ready(VkCommandBuffer cmd, VkPipelineStageFlags2 stage) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = stage;
    b.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}
} // namespace

void AircraftLight::create(const Gpu &gpu, const Model &mesh, const Buffer &geometry) {
    {
        Tree tree(mesh, params);
        if (!params.faces) {
            return;
        }
        hierarchy.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, tree.nodes.data(),
                         tree.nodes.size() * sizeof(F4), tree.faces.data(),
                         tree.faces.size() * sizeof(Tri));
    }
    samples.create(gpu, 4ull * params.faces * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                   false);
    Binding vertices = storage(geometry);
    vertices.buffer.range = mesh.vertices.size() * sizeof(Vertex);
    auto bindings = {vertices, storage(hierarchy), storage(samples)};
    trace.compute(gpu, "aircraftlight.comp", bindings, sizeof(Params));
    project.compute(gpu, "aircraftlight_project.comp", bindings, sizeof(Params));
}

double AircraftLight::bake(const Gpu &gpu, bool timing) const {
    if (!params.faces) {
        return 0.;
    }
    // A long ray dispatch can monopolise the graphics queue even at startup.
    // Yield a complete job to the scheduler between bounded ranges, including
    // when the offline tool requests many more samples than the live bake.
    constexpr uint32_t group = 64;
    constexpr uint32_t rayBudget = 3 * group * 32768;
    uint32_t groups = std::max(1u, rayBudget / (3 * group * std::max(1u, params.rays)));
    Frame batch;
    batch.create(gpu, 0, timing);
    double elapsed{};
    for (Params p = params; p.base < params.faces; p.base += groups * group) {
        auto cmd = batch.begin();
        trace.bind(cmd, 0, &p);
        auto left = (params.faces - p.base + group - 1) / group;
        vkCmdDispatch(cmd, std::min(groups, left), 1, 1);
        // Keep global triangle indices and project once, after all ranges.
        if (left <= groups) {
            ready(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
            project.bind(cmd, 0, &params);
            vkCmdDispatch(cmd, (params.vertices + group - 1) / group, 1, 1);
            ready(cmd, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT);
        }
        batch.mark("light");
        batch.submit();
        batch.wait();
        elapsed += batch.report.total;
    }
    return elapsed;
}

bool lighting::read(Model &mesh, const char *path) {
    auto close = [](std::FILE *f) { std::fclose(f); };
    std::unique_ptr<std::FILE, decltype(close)> file(std::fopen(path, "rb"), close);
    if (!file) {
        return false;
    }
    Header h;
    size_t poses{};
    if (std::fread(&h, sizeof h, 1, file.get()) != 1 || h.format != Header::magic ||
        h.revision != Header{}.revision || h.vertices != mesh.vertices.size() ||
        h.rays < AircraftLight::Params{}.rays || h.geometry != meshId(mesh, poses)) {
        return false;
    }
    std::vector<uint32_t> data(h.vertices + poses);
    if (std::fread(data.data(), sizeof(uint32_t), data.size(), file.get()) != data.size() ||
        std::fgetc(file.get()) != EOF || std::ferror(file.get()) || h.payload != payloadId(data)) {
        return false;
    }
    size_t extra = h.vertices;
    for (size_t i = 0; i < h.vertices; i++) {
        uint32_t high = data[i] >> 24;
        if (high < 2 || high > 126) {
            return false;
        }
        float part = mesh.vertices[i].param.z;
        if (airbrake(part) && std::floor(std::bit_cast<float>(data[extra++])) != part) {
            return false;
        }
    }
    extra = h.vertices;
    for (size_t i = 0; i < h.vertices; i++) {
        mesh.vertices[i].normal.w = std::bit_cast<float>(data[i]);
        float &part = mesh.vertices[i].param.z;
        if (airbrake(part)) {
            part = std::bit_cast<float>(data[extra++]);
        }
    }
    return true;
}

void uploadAircraftLight(const Gpu &gpu, Model &mesh, Buffer &geometry) {
    bool loaded = lighting::read(mesh, "assets/aircraftlight.efa");
    portrait::personalize(mesh);
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    mesh.vertices.data(), mesh.vertices.size() * sizeof(Vertex),
                    mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t));
    if (loaded) {
        return;
    }
    AircraftLight light;
    light.create(gpu, mesh, geometry);
    light.bake(gpu);
}
} // namespace fly::wyvern
