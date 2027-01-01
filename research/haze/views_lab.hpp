#pragma once
#include "sites.hpp"

namespace hazelab {
using namespace fly;

inline View configuration(std::string_view name) {
    if (name == "olden" || name == "vatn" || name == "tafjord" || name == "hoven") {
        return hazeView(name);
    }
    if (name == "dusk" || name == "low" || name == "high" || name == "cloudy" || name == "back" ||
        name == "waves" || name == "upper") {
        View view = reference("olden");
        auto &s = view.scene;
        view.extent = {1152, 648};
        s.density = 192.;
        if (name == "dusk") {
            s.light.sun = orientation(rad(189.), rad(7.)).forward;
            s.camera.axes = orientation(rad(180.), rad(-2.), rad(12.));
        } else if (name == "low") {
            s.camera.eye = {4760., 4610., 220.};
            s.light.sun = orientation(rad(215.), rad(11.)).forward;
            s.camera.axes = orientation(rad(171.), rad(4.), rad(-16.));
        } else if (name == "waves") {
            s.camera.eye = {4760., 4610., 32.};
            s.camera.axes = orientation(rad(171.), rad(-18.), rad(-32.));
        } else if (name == "upper") {
            s.camera.eye = {3200., 4000., 13200.};
            s.camera.axes = orientation(rad(162.), rad(-44.), rad(-38.));
            s.weather.cover = .65;
        } else if (name == "high") {
            s.camera.eye = {3200., 4000., 9400.};
            s.light.sun = orientation(rad(315.), rad(59.)).forward;
            s.camera.axes = orientation(rad(162.), rad(-53.), rad(-21.));
        } else if (name == "cloudy") {
            s.weather.cover = .76;
            s.light.sun = orientation(rad(218.), rad(36.)).forward;
            s.camera.axes = orientation(rad(182.), rad(-9.), rad(-7.));
        } else {
            s.camera.eye = {3300., -4000., 2350.};
            s.light.sun = orientation(rad(177.), rad(24.)).forward;
            s.camera.axes = orientation(rad(17.), rad(-13.), rad(23.));
        }
        return view;
    }
    throw std::runtime_error(
        "Expected olden, vatn, tafjord, hoven, dusk, low, waves, high, upper, cloudy or back");
}

} // namespace hazelab
