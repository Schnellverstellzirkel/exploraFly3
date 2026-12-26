#pragma once
#include "eyewear.hpp"
#include "optics.hpp"
#include "rhythm.hpp"

namespace fly::itinerary {
// Match the four physical cameras in Journey at zero pan, tilt and zoom.
inline Camera observe(const AirView &craft, Mount id, const RigStabilizer &rig, double aspect) {
    if (id == Mount::cockpit) {
        auto pivot = craft.centre + craft.axes.world(wyvern::eye + eyewear::pivot);
        auto view = eyewear::view(craft, actionFov(aspect, eyewear::wide));
        return rig.pilot(view, craft.axes, pivot);
    }
    return rig.apply(mount(id).camera(craft, actionFov(aspect)), craft.axes);
}
} // namespace fly::itinerary
