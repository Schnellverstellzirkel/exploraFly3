#include "mount.hpp"
#include "rearview.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

int main() {
    auto model = build();
    RearCone cone;
    int fixed = 0, moving = 0;
    double rigid = 0., minDet = 1., maxExcursion = 0., tipTravel = 0., cameraDrift = 0.;
    std::vector<V3> pose(model.vertices.size());
    auto movingPoint = [&](uint32_t k, double strength) {
        auto &v = model.vertices[k];
        return sweptPoint(v.point.xyz(), strength, int(v.param.z));
    };
    for (int frame = 0; frame <= 24; ++frame) {
        double deployment = frame / 24.;
        for (uint32_t k = 0; k < model.vertices.size(); ++k) {
            auto &v = model.vertices[k];
            V3 p = v.point.xyz(), q = movingPoint(k, deployment);
            pose[k] = q;
            if (deployment == 0. && norm2(q - p) != 0.) {
                return 1;
            }
            if (norm2(q - p) == 0.) {
                if (frame == 24) {
                    ++fixed;
                }
                continue;
            }
            if (frame == 24) {
                ++moving;
            }
            if (p.y <= sweepCutoff || p.x * q.x < 0 || p.z != q.z) {
                return 2;
            }
            if (std::abs(p.x) > 6.70) {
                tipTravel = std::max(tipTravel, p.y - q.y);
            }
            // Bound every intermediate pose with a single rest-space
            // sphere for the compact mirror's static per-plane tests.
            double limit = std::abs(sweptAngle(p, 1., int(v.param.z))) * fly::length(sweepArm(p));
            maxExcursion = std::max(maxExcursion, fly::length(q - p));
            if (fly::length(q - p) > limit + 1.e-12 ||
                (cone.outside(p, limit) & ~cone.outside(q))) {
                return 3;
            }
            V3 left = sweptPoint({-p.x, p.y, p.z}, deployment, int(v.param.z));
            if (norm2(left - V3{-q.x, q.y, q.z}) > 1.e-24) {
                return 4;
            }
        }
        for (uint32_t k = 0; k < model.beginRotors; k += 3) {
            auto a = model.indices[k], b = model.indices[k + 1], c = model.indices[k + 2];
            V3 pa = model.vertices[a].point.xyz(), pb = model.vertices[b].point.xyz(),
               pc = model.vertices[c].point.xyz();
            if (norm2(pa - pose[a]) + norm2(pb - pose[b]) + norm2(pc - pose[c]) == 0.) {
                continue;
            }
            double da = std::abs(sweptAngle(pa, deployment, int(model.vertices[a].param.z)));
            double db = std::abs(sweptAngle(pb, deployment, int(model.vertices[b].param.z)));
            double dc = std::abs(sweptAngle(pc, deployment, int(model.vertices[c].param.z)));
            if (da == db && db == dc) {
                rigid = std::max(rigid,
                                 std::abs(fly::length(pb - pa) - fly::length(pose[b] - pose[a])));
                continue;
            }
            auto before = cross(pb - pa, pc - pa);
            auto after = cross(pose[b] - pose[a], pose[c] - pose[a]);
            if (std::abs(before.z) > 1.e-9 && std::abs(before.z) > .1 * fly::length(before)) {
                double d = after.z / before.z;
                minDet = std::min(minDet, d);
                if (d <= 0.) {
                    printf("inverted at %u · %.3f %.3f %.3f · d=%.5f\n", k, pa.x, pa.y, pa.z, d);
                    return 5;
                }
            }
        }
        AirView craft;
        craft.centre = {-8000., 45130., -93.};
        craft.axes = orientation(rad(86.), rad(-7.), rad(113.));
        craft.boost = deployment;
        for (auto id : {Mount::port, Mount::starboard, Mount::fin, Mount::cockpit}) {
            auto rig = mount(id);
            auto lens = rig.camera(craft, rad(52.), rad(-8.), rad(10.));
            auto aim = orientation(rig.yaw + rad(-8.), rig.pitch + rad(10.)).forward;
            V3 target = sweptPoint(rig.position + .25 * aim, deployment);
            V3 installed = craft.axes.local(lens.eye - craft.centre + lens.axes.forward * .25);
            cameraDrift = std::max(cameraDrift, fly::length(installed - target));
        }
    }
    printf("Sweep · 25 poses · %d stationary · %d moving · max displacement %.5f m · tip aft %.4f "
           "m · least projected area ratio %.5f · rigid error %.3g m · mount error %.3g m\n",
           fixed, moving, maxExcursion, tipTravel, minDet, rigid, cameraDrift);
    return fixed > 50000 && moving > 5000 && tipTravel > 1.0 && tipTravel < 1.1 && minDet > .14 &&
                   rigid < 1.e-12 && cameraDrift < 1.e-10
               ? 0
               : 6;
}
