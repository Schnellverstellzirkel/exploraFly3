#include "traveler.hpp"
#include <cmath>
#include <cstdio>

using namespace fly;
#include "../../shaders/traveler.inc"

// Check the actual indexed mesh, including the back slopes that become
// visible only when the pilot moves away from the original survey pose.
int main() {
    auto cabin = traveler::interior();
    bool failed = false;
    for (int part : {Cowling, CowlGasket, Felt, PanelLip}) {
        int count = 0, invalid = 0, mixed = 0;
        double alignment = 1., neighbour = 1.;
        for (size_t i = 0; i < cabin.indices.size(); i += 3) {
            auto vertex = [&](size_t j) -> const traveler::Vertex & {
                return cabin.vertices[cabin.indices[i + j % 3]];
            };
            if (int(vertex(0).point.w) != part) {
                continue;
            }
            ++count;
            auto origin = vertex(0).point.xyz();
            auto area = cross(vertex(1).point.xyz() - origin, vertex(2).point.xyz() - origin);
            auto face = unit(area);
            // The bound mat and the tangencies of the rolls may be vertical.
            bool good = length(area) > 0. && face.z >= -1e-6;
            int forward = 0;
            for (size_t j = 0; j < 3; ++j) {
                auto n = vertex(j).normal.xyz();
                double f = dot(n, face), e = dot(n, vertex(j + 1).normal.xyz());
                forward += f > 0.;
                alignment = std::min(alignment, f);
                neighbour = std::min(neighbour, e);
                good &= int(vertex(j).point.w) == part && std::abs(norm2(n) - 1.) < 1e-6 &&
                        f > 0. && e > 0.;
            }
            mixed += forward > 0 && forward < 3;
            invalid += !good;
        }
        std::printf("part %d  triangles %d  mixed %d  invalid %d  min face %.3f  min edge %.3f\n",
                    part, count, mixed, invalid, alignment, neighbour);
        failed |= !count || invalid;
    }
    return failed;
}
