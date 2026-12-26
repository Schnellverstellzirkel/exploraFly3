#include "contact.detail.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>

using namespace fly;

// Independent 1 m lidar evidence conditions material placement. This export
// records the actual rendered triangle vertices to check foundation fit too.
int main(int argc, char **argv) try {
    const char *path = "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    std::vector<Lake> lakes;
    resident::Runs runs;
    runs.find(field, lakes);
    ContactLakes guard;
    guard.assign(field, runs.spans);
    contact::VertexCache cache(field, {&guard});
    constexpr int n = 410 * contact::cuts;
    std::vector<float> z((n + 1) * (n + 1));
    for (int j = 0; j <= n; ++j) {
        for (int i = 0; i <= n; ++i) {
            int u = (gridSide / 2 + 280) * contact::cuts + i;
            int v = (gridSide / 2 + 100) * contact::cuts + j;
            auto p = field.origin + V3{u * contact::spacing, v * contact::spacing, 0.};
            z[j * (n + 1) + i] = float(cache(u, v, field.ground(p)));
        }
    }
    std::ofstream out(argc > 1 ? argv[1] : ".cache/plots/ground.bin", std::ios::binary);
    out.write(reinterpret_cast<const char *>(z.data()), z.size() * sizeof(float));
    out.close();
    if (!out) {
        throw std::runtime_error("Can't write field-ground validation mesh");
    }
    printf("SW (2800,1000), %dx%d %.3f m spacing\n", n + 1, n + 1, contact::spacing);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
