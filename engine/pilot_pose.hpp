#pragma once
#include "rotation.hpp"
#include "wyvern.hpp"

namespace fly {
// Bone transforms in the airframe. The eye, reflected skin, shoulder
// harness and control grips must all use the same predicted sample.
struct PilotPose {
    static constexpr V3 skull = wyvern::eye + V3{0., -.081, -.026};
    static constexpr V3 shoulders{0., -.241, 1.311};
    static constexpr V3 neck{0., -.251, 1.366};
    Rotation head, trunk;
    V3 headShift{}, trunkShift{};
    double eyePan{}, eyeTilt{}, blink{};

    V3 onHead(V3 p) const { return head * p + headShift; }

    V3 onChest(V3 p) const { return trunk * p + trunkShift; }
};

// Two quaternion + translation pairs. Stored once per view in the
// existing scene buffer. The matrices are independent of mirror parity.
struct PilotFrame {
    F4 cranium{0, 0, 0, 1}, headShift{}, chest{0, 0, 0, 1}, trunkShift{};
    F4 eyes{};

    static PilotFrame encode(const PilotPose &p) {
        return {pack(p.head.v, p.head.w),
                pack(p.headShift),
                pack(p.trunk.v, p.trunk.w),
                pack(p.trunkShift),
                {float(p.eyePan), float(p.eyeTilt), float(p.blink), 0}};
    }
};

static_assert(sizeof(PilotFrame) == 5 * sizeof(F4));
} // namespace fly
