// Access the section generator without exporting a production test interface.
#include "../../engine/rotorview.cpp"
#include <chrono>
#include <cstdio>

int main() {
    using namespace fly;
    auto mesh = wyvern::build();
    using Clock = std::chrono::steady_clock;
    F4 shape{};
    auto check = buildSections(mesh, shape);
    if (shape.x > extent || shape.z >= rotorAxialBound ||
        std::hypot(shape.x, shape.z + .5 * (rotorFront - rotorRear)) > rotorVolumeRadius) {
        std::fprintf(stderr, "Rotor geometry exceeds the lookup or shadow filter bounds\n");
        return 2;
    }
    size_t bytes = check.size() * sizeof(Pixel);
    std::array<double, 61> times;
    for (auto &t : times) {
        auto begin = Clock::now();
        auto table = buildSections(mesh, shape);
        auto end = Clock::now();
        if (table != check) {
            return 1;
        }
        t = std::chrono::duration<double, std::milli>(end - begin).count();
    }
    std::sort(times.begin(), times.end());
    printf("%zu airframe vertices, %zu lookup bytes, %zu estimated peak scratch bytes\n",
           mesh.vertices.size(), bytes,
           cacheSize * sizeof(EdgeCache) + sizeof(Column) + rotorFaceHeight * sizeof(Visible) +
               bytes + sizeof(Face) * (mesh.endRotors - mesh.beginRotors) / 24 +
               96 * (sizeof(Face *) + sizeof(Segment)));
    printf("CPU bake, 61 repeats, p50/95/99 %.4f / %.4f / %.4f ms\n", times[30], times[57],
           times[59]);
    printf("spinner radii/slopes %.4f %.4f %.4f %.4f\n", check[columns][0] / 32767.,
           check[columns][1] / 32767., check[columns][2] / 32767., check[columns][3] / 32767.);
}
