#include "traveler.hpp"
#include <cstdio>
#include <string_view>

using namespace fly;
using vec3 = V3;
#include "../../shaders/traveler.inc"
#include "../../shaders/traveler_shaft.inc"

// Read the same shaft and the actual tessellated receivers as the renderer.
// Sample the loft interiors away from moving silhouettes.
int main(int argc, char **argv) {
    bool shoulders = argc == 2 && std::string_view(argv[1]) == "--enamel";
    bool deck = argc == 2 && std::string_view(argv[1]) == "--felt";
    if (argc != 1 && !shoulders && !deck) {
        std::fprintf(stderr, "usage: survey-receivers [--enamel|--felt]\n");
        return 2;
    }
    for (auto v : {hub, axis, right}) {
        std::printf("%.9g %.9g %.9g\n", v.x, v.y, v.z);
    }
    std::printf("%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", radius, pitchRoot,
                bladeLead, bladeBreak, wideChord, taper, tipStart, centreSlope, centreBend,
                pitchShift);
    auto mesh = traveler::interior();
    if (deck) {
        // Retain every loft station so we can sample the first cut row
        // and compare depths along identical bearings across revisions.
        for (auto &v : mesh.vertices) {
            if (int(v.point.w) == Felt) {
                std::printf("%.9g %.9g %.9g %.9g %.9g\n", v.coordinates.x, v.coordinates.y,
                            v.point.x, v.point.y, v.point.z);
            }
        }
        return 0;
    }
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto vertex = [&](size_t j) -> const traveler::Vertex & {
            return mesh.vertices[mesh.indices[i + j % 3]];
        };
        int part = int(vertex(0).point.w);
        if (part != Cowling && part != Felt) {
            continue;
        }
        if (shoulders) {
            // Cover the rolled shoulders as well as the centre. Retain
            // normals so the reflected ray can move with the survey eye.
            if (part != Cowling) {
                continue;
            }
            auto mean = [&](auto member) {
                return ((vertex(0).*member).xyz() + (vertex(1).*member).xyz() +
                        (vertex(2).*member).xyz()) / 3.;
            };
            auto uv = mean(&traveler::Vertex::coordinates);
            auto p = mean(&traveler::Vertex::point);
            auto n = mean(&traveler::Vertex::normal);
            if (uv.x > 6. / 84 && uv.x < 80. / 84 && uv.y > 3. / 22 && uv.y < 21. / 22 &&
                dot(n, unit(-p)) > .008) {
                std::printf("%.9g %.9g %.9g %.9g %.9g %.9g\n", p.x, p.y, p.z, n.x, n.y, n.z);
            }
            continue;
        }
        for (size_t j = 0; j < 3; j++) {
            // Use all permutations of the area quadrature weights (4,1,1)/6.
            auto interpolate = [&](auto member) {
                auto p = [&](size_t k) { return (vertex(k).*member).xyz(); };
                return (p(j) * 4. + p(j + 1) + p(j + 2)) / 6.;
            };
            auto uv = interpolate(&traveler::Vertex::coordinates);
            bool enamel = part == Cowling;
            if (uv.y <= .12 || uv.y >= .87 || uv.x <= (enamel ? .25 : .37) ||
                uv.x >= (enamel ? .72 : .81)) {
                continue;
            }
            auto p = interpolate(&traveler::Vertex::point);
            std::printf("%d %.9g %.9g %.9g\n", int(enamel), p.x, p.y, p.z);
        }
    }
}
