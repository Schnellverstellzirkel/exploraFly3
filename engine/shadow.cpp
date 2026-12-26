#include "shadow.hpp"
#include <cstring>

namespace fly {
Sweep Sweep::forSun(VkExtent2D size, V3 sun) {
    bool swapped = std::abs(sun.y) > std::abs(sun.x);
    double a = swapped ? sun.y : sun.x, b = swapped ? sun.x : sun.y;
    double slope = std::abs(a) > 1e-8 ? -b / std::abs(a) : 0.;
    double metres = gridStep * std::sqrt(1. + slope * slope);
    auto rise = [&](double angle) {
        return metres * std::tan(std::clamp(angle, .00001, rad(89.5)));
    };
    double angle = std::asin(std::clamp(sun.z, -1., 1.));
    float steps = float(swapped ? size.height : size.width);
    float offset = float(std::ceil(std::max(0., double(float(slope) * steps))));
    return {{float(swapped), a > 0 ? -1.f : 1.f, float(slope), a > 0 ? steps - 1 : 0},
            {float(rise(angle + .00465)), float(rise(angle - .00465)), offset, 0}};
}

int Sweep::lineCount(VkExtent2D size) const {
    int major = axis.x > 0 ? size.height : size.width,
        minor = axis.x > 0 ? size.width : size.height;
    return minor + int(std::ceil(std::abs(axis.z) * float(major))) + 1;
}

void Shadow::create(const Gpu &gpu, const Image &heights) {
    field.create(gpu, heights.extent, VK_FORMAT_R32_SFLOAT,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    pass.compute(gpu, "shadow.comp", {texture(heights, gpu.linear), output(field)}, sizeof(Sweep));
}

bool Shadow::update(VkCommandBuffer cmd, V3 sun) {
    auto next = Sweep::forSun(field.extent, sun);
    if (initialized && memcmp(&next, &sweep, sizeof next) == 0) {
        return false;
    }
    sweep = next;
    initialized = true;
    field.transition(cmd, storeOnly);
    pass.bind(cmd, 0, &sweep);
    vkCmdDispatch(cmd, sweep.lineCount(field.extent), 1, 1);
    field.transition(cmd, sampled);
    return true;
}
} // namespace fly
