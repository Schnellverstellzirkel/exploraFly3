// Validate absolute canopy ranges, independent of the simulator's vegetation map.
// Contains modified Copernicus Sentinel data 2018 and adapted ©Kartverket
// terrain and canopy lidar CC BY 4.0. See README.md and assets/SOURCES.md.
#include "../../tools/survey-input.hpp"
#include <cstdio>
#include <exception>

int main() try {
    using namespace source;
    TIFFSetWarningHandler(nullptr);
    Canopy canopy;
    constexpr int width = N / 10;
    std::array<Band, 3> refl;
    int channel = 0;
    for (auto band : {"B03", "B04", "B08"}) {
        auto &values = refl[channel++];
        values.resize(width * width);
        auto file = std::string(".cache/sentinel/S2A_32VLP_20180726_1_L2A-") + band + ".tif";
        int x0 = (lidarX - 300000) / 10, y1 = (6900000 - lidarY) / 10;
        tile<uint16_t>(file, 10980, 1024, x0, y1 - width, x0 + width, y1,
                       [&](int x, int y, const uint16_t *row, int count) {
                           std::copy_n(row, count, &values[(y1 - 1 - y) * width + x - x0]);
                       });
    }
    puts("cover,height,altitude,nz,green,red,nir");
    for (int j = 1; j < width - 1; ++j) {
        for (int i = 1; i < width - 1; ++i) {
            const int sample = j * width + i;
            float nz = 0, h = 0, over = 0, height = 0;
            for (int b = 0; b < 10; ++b) {
                for (int a = 0; a < 10; ++a) {
                    const int k = (10 * j + b) * N + 10 * i + a;
                    float dx = .05f * (canopy.ground[k + 10] - canopy.ground[k - 10]);
                    float dy = .05f * (canopy.ground[k + N * 10] - canopy.ground[k - N * 10]);
                    float z = 1 / std::sqrt(1 + dx * dx + dy * dy);
                    nz += z;
                    h += canopy.ground[k];
                    over += canopy.cover[k] >= 5;
                    height += canopy.cover[k];
                }
            }
            if (over >= 60 && h >= 4000 && h < 100000) {
                std::printf("%.2f,%.2f,%.2f,%.4f,%d,%d,%d\n", .01 * over, .01 * height,
                            .01 * h, .01 * nz, refl[0][sample], refl[1][sample], refl[2][sample]);
            }
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
