// Feed the actual indexed rest mesh into the research-only survey. Never export
// source images, shaded game frames, geometry from other projects or packages.
#include "wyvern.hpp"

#include <array>
#include <cstdio>

int main() {
    using namespace fly::wyvern;
    const auto model = build();
    if (model.indices.size() % 3 || model.vertices.empty()) {
        return 1;
    }
    auto put = [](const auto &x) { return fwrite(&x, sizeof x, 1, stdout) == 1; };
    if (!put(uint32_t(model.vertices.size())) || !put(uint32_t(model.indices.size()))) {
        return 2;
    }
    for (const auto &v : model.vertices) {
        if (!put(std::array<float, 4>{v.point.x, v.point.y, v.point.z, v.point.w})) {
            return 3;
        }
    }
    for (uint32_t index : model.indices) {
        if (index >= model.vertices.size() || !put(index)) {
            return 4;
        }
    }
    return fflush(stdout) == 0 ? 0 : 5;
}
