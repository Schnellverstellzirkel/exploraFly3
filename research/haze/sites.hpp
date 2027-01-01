#pragma once
#include "views.hpp"

// Narrow subview of the May 2025 Hoven panorama. The scene uses the same
// reference frame as tests/look, with an eye measured from the survey centre.
inline fly::View hazeView(std::string_view name) {
    if (name != "hoven") {
        return fly::reference(name);
    }
    using namespace fly;
    auto view = reference("olden");
    view.extent = {720, 620};
    view.scene.camera = {{6768.94733, 18288.7968, 956.388011388},
                         orientation(rad(178.95298), rad(-1.07343), rad(.74079)),
                         rad(2.327950032)};
    view.scene.light = {orientation(rad(254.52186), rad(33.6710756)).forward, 9.35};
    view.scene.density = 168.;
    return view;
}
