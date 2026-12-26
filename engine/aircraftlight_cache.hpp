#pragma once
#include "hinges.hpp"
#include <array>
#include <bit>
#include <span>

namespace fly::wyvern::lighting {
// Rebuild derived data if either the input mesh or the transfer
// representation changes. Cache checksums use the FNV-1a constants on
// native words, independently of any driver pipeline cache.
struct Header {
    static constexpr uint32_t magic = 0x31414645; // EFA1
    uint32_t format = magic, vertices{}, rays{}, revision{3};
    uint64_t geometry{}, payload{};
};

static_assert(sizeof(Header) == 32 && sizeof(Vertex) == 48);

inline uint64_t mix(uint64_t a, uint64_t word) {
    return (a ^ word) * 1099511628211ull;
}

inline bool airbrake(float part) {
    return part >= 15.f && part < 19.f;
}

inline uint64_t meshId(const Model &mesh, size_t &poses) {
    // Independent accumulators expose parallel multiplies. Include all
    // vertex attributes, indices and the end of the opaque caster list.
    uint64_t a = 14695981039346656037ull, b = mesh.inside, c = mesh.vertices.size();
    for (double x : {brakeLowerDegrees, brakeUpperDegrees}) {
        a = mix(a, std::bit_cast<uint64_t>(x));
    }
    for (const auto &h : {brakeLower, brakeUpper}) {
        for (double x : {h.start, h.y, h.z, h.rise, h.sweep}) {
            c = mix(c, std::bit_cast<uint64_t>(x));
        }
    }
    poses = 0;
    for (const auto &v : mesh.vertices) {
        poses += airbrake(v.param.z);
        auto parts = std::bit_cast<std::array<uint64_t, 6>>(v);
        a = mix(mix(a, parts[0]), parts[1]);
        b = mix(mix(b, parts[2]), parts[3]);
        c = mix(mix(c, parts[4]), parts[5]);
    }
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        a = mix(a, mesh.indices[i]);
        b = mix(b, mesh.indices[i + 1]);
        c = mix(c, mesh.indices[i + 2]);
    }
    return mix(mix(a, b), c);
}

inline uint64_t meshId(const Model &mesh) {
    size_t unused;
    return meshId(mesh, unused);
}

inline uint64_t payloadId(std::span<const uint32_t> payload) {
    uint64_t h = 14695981039346656037ull;
    for (uint32_t x : payload) {
        h = mix(h, x);
    }
    return h;
}

// On failure the original AO metadata remains intact for the live bake.
bool read(Model &mesh, const char *path);
} // namespace fly::wyvern::lighting
