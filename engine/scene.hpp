#pragma once
#include "sky.hpp"
#include "waves.hpp"
#include "terrain.hpp"
#include "pilot_pose.hpp"
#include "ridge_frame.hpp"

namespace fly {
// std140 layout shared by all camera passes in scene.glsl.
struct Uniforms {
    SkyFrame sky;
    GridFrame grid;
    F4 options;
    F4 sweep;
    Lens mirrorLens;
    std::array<F4, water::bands> waves, phase;
    F4 wingCentre, lightX, lightY; // lightY.w carries the signed exposure time gradient.
    F4 weather;
    Regions regions;
    F4 breeze;
    F4 cloudBeam, cloudDiffuse;
    F4 groveCentre, groveX, groveY;
    F4 standBeam; // Local light origin relative to the eye, and grove-to-local scale.
    SkyTilt tilt;
    PilotFrame pilot;
    F4 forestBed, bedX, bedY;
    std::array<uint32_t, 16> jointPages{};
    RidgeFrame ridge{};
};

constexpr VkDeviceSize sceneStride = 1024;
static_assert(sizeof(Uniforms) <= sceneStride);
} // namespace fly
