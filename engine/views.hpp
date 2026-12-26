#pragma once
#include "renderer.hpp"
#include <string_view>
#include <stdexcept>

namespace fly {
// Fixed camera for comparison and for jumping to the same places in flight.
// Each eye is relative to the centre of its own survey region.
struct View {
    const char *map;
    VkExtent2D extent;
    Scene scene;
};

inline View reference(std::string_view name) {
    Scene s;
    if (name == "olden") {
        s.weather.cover = 0.;
        s.camera = {{5009.4529, 5600.4988, 985.7964},
                    orientation(rad(184.782), rad(-12.6264), rad(-1.8058)),
                    rad(47.392755)};
        s.light = {orientation(rad(193.), rad(51.)).forward, 12};
        s.density = 320.;
        return {"assets/olden.efh", {1280, 786}, s};
    }
    if (name == "vatn") {
        s.weather.offset = s.weather.wind * 12998.;
        s.camera = {{-6975.78, -5372.67, 1597.65},
                    orientation(rad(-2.38783), rad(-33.61715), rad(3.768566)),
                    rad(60.87043)};
        s.light = {orientation(rad(245.), rad(49.)).forward, 12};
        s.density = 320.;
        return {"assets/fjord.efh", {718, 1280}, s};
    }
    if (name == "tafjord") {
        s.camera = {{4526.326536, -7345.842029, 2002.083704},
                    orientation(rad(311.468782), rad(-3.329045), rad(23.106735)),
                    rad(97.01056)};
        s.light = {orientation(rad(220.), rad(47.)).forward, 12};
        s.density = 320.;
        return {"assets/tafjord.efh", {719, 1280}, s};
    }
    throw std::runtime_error("Unknown view");
}
} // namespace fly
