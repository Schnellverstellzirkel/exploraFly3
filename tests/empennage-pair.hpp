#pragma once
#include "empennage.hpp"
#include "renderer.hpp"

// Private A/B build only. Store both index streams in the same GPU buffer
// and use exactly the same vertex data, commands and view for each pair.
namespace fly::wyvern {
void recordFittings(Builder &b);
void appendControl(Builder &b);
} // namespace fly::wyvern

void timeFittings(const fly::Gpu &gpu, fly::Renderer &renderer, const fly::Terrain &field,
                  fly::Scene scene, int frames);
void registeredCamera(fly::Scene &scene);
