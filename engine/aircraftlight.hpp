#pragma once
#include "pass.hpp"
#include "wyvern.hpp"

namespace fly::wyvern {
// Startup-only scratch. Traces in aircraft metres and stores directional
// visibility in normal.w plus two poses in the unused fractional part
// of the deflecting brake vertices' part identifier.
struct AircraftLight {
    struct Params {
        uint32_t nodes{}, firstFace{}, faces{}, vertices{}, rays{24};
        float probe{2.f / 3}, gain{2.f};
        uint32_t base{};
        F4 rotation[4]{};
    } params;

    static_assert(sizeof(Params) == 96);

    Buffer hierarchy, samples;
    Pass trace, project;

    void create(const Gpu &gpu, const Model &mesh, const Buffer &geometry);
    double bake(const Gpu &gpu, bool timing = false) const;
};

// Single startup transaction. Keep the vertex and index payloads in the
// same device-local allocation consumed by both shadow and colour passes.
void uploadAircraftLight(const Gpu &gpu, Model &mesh, Buffer &geometry);
} // namespace fly::wyvern
