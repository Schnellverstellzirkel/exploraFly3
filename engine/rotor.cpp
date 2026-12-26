#include "foil.hpp"

namespace fly::wyvern {
namespace {
// Radius, then local chord, relative thickness and sweep. Opposite
// handedness on the aft row. Nominal blade pitch for a cruise snapshot.
const Loft<10> blade({{{.284, {.14, .47, 0}},
                       {.431, {.161, .37, 0}},
                       {.525, {.209, .229, .005}},
                       {.699, {.265, .162, .026}},
                       {.93, {.277, .131, .035}},
                       {1.31, {.249, .108, .043}},
                       {1.698, {.182, .087, .055}},
                       {1.887, {.127, .075, .062}},
                       {1.962, {.078, .069, .069}},
                       {propRadius, {.003, .067, .067}}}});
} // namespace

void Builder::rotors() {
    for (int row = 0; row < 2; row++) {
        double y = row ? rearRotor : frontRotor;
        double hand = row ? -1. : 1.;
        part = 1 + row;
        for (int i = 0; i < 4; i++) {
            double a = pi * .5 * i;
            V3 radial{std::sin(a), 0, std::cos(a)};
            V3 tangent{hand * std::cos(a), 0, -hand * std::sin(a)};
            V3 centre{0, y, 0};
            rod(dark, centre + radial * .258, centre + radial * .487, .123, .093, 16);
            // Close the socket on the exact shoulder ring. Its end face
            // shares positions with the taper but has a sharp normal break.
            uint32_t first = vertices.size();
            for (uint32_t j = 0; j < 16; ++j) {
                auto v = vertices[first - 17 + j];
                v.normal = pack(radial, occlusion);
                vertices.push_back(v);
                if (j > 1) {
                    indices.insert(indices.end(), {first, first + j - 1, first + j});
                }
            }
            patch(
                prop, 20, 18,
                [&](double u, double v) {
                    double r = blade.position(v);
                    V3 d = blade(r);
                    double pitch = std::atan2(93., 128. * r) + rad(5.);
                    V3 chord = tangent * std::cos(pitch) + north * std::sin(pitch);
                    V3 lift = north * std::cos(pitch) - tangent * std::sin(pitch);
                    Profile profile(u, d.y, .018, 0);
                    return centre + radial * r + tangent * d.z +
                           (chord * (.44 - profile.fraction) + lift * profile.height) * d.x;
                },
                hand > 0.);
        }
    }
    part = 0;
}
} // namespace fly::wyvern
