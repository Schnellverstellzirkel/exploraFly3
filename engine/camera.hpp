#pragma once
#include "space.hpp"

namespace fly {
// A pixel centre is (i+0.5,j+0.5). Vulkan viewport has positive height.
// These four vec4s are shared by rays and projection in shaders/view.glsl.
struct Lens {
    F4 right, forward, up;
    F4 offset{}; // XY jitter in NDC. Z shutter seconds on the main camera.

    V3 ray(double ndcX, double ndcY) const {
        return unit(forward.xyz() + right.xyz() * ((ndcX + offset.x) * right.w) -
                    up.xyz() * ((ndcY + offset.y) * up.w));
    }

    V3 project(V3 relative) const {
        double depth = dot(relative, forward.xyz());
        return {dot(relative, right.xyz()) / (depth * right.w) - offset.x,
                -dot(relative, up.xyz()) / (depth * up.w) - offset.y, forward.w / depth};
    }
};

static_assert(sizeof(Lens) == 64);

struct Camera {
    Point eye{};
    Axes axes{};
    double verticalFov = rad(56);
    double nearPlane = 0.1;
    double offsetX{}, offsetY{};

    Lens lens(double aspect) const {
        double y = std::tan(verticalFov * 0.5);
        return {pack(axes.right, aspect * y),
                pack(axes.forward, nearPlane),
                pack(axes.up, y),
                {float(offsetX), float(offsetY)}};
    }
};

// Looking up through a horizontal mirror reverses handedness. Flip the
// image vertically as well to keep the same winding and backface test.
inline Camera reflectionOf(Camera c, double overscan = 1.12) {
    c.offsetX = c.offsetY = 0; // Reflections use a stable, overscanned view.
    c.eye.z = -c.eye.z;
    c.axes.right.z *= -1;
    c.axes.forward.z *= -1;
    c.axes.up.z *= -1;
    c.axes.up = -c.axes.up;
    c.verticalFov = 2 * std::atan(overscan * std::tan(c.verticalFov * .5));
    return c;
}

// A narrow field of view still sees rough water reflecting light far
// outside the frame. Reserve a cone of about 2.4 times the RMS surface
// slope (0.17 at 4.8 m/s). Only the capture depends on this open-water
// estimate. The water shader uses the actual local slope distribution.
inline Camera waterReflection(Camera c, double windSpeed) {
    Camera mirror = reflectionOf(c);
    double cone = .4 * std::sqrt(std::clamp(windSpeed / 4.8, 0., 2.25));
    double half = std::tan(.5 * mirror.verticalFov);
    // Round the corner of max(half, cone) so zooming through the
    // change of scale leaves the angular velocity continuous.
    double band = .15 * cone;
    if (half < cone + band) {
        double d = std::max(0., half - (cone - band));
        mirror.verticalFov = 2. * std::atan(cone + .25 * d * d / band);
    }
    return mirror;
}
} // namespace fly
