#include "detect.hpp"
#include "../../tools/crown-fit.hpp"
#include <fstream>

// Recreate the packed survey outside direct lidar coverage in the training
// patch. Also expose the original cover to measure the cost of prediction.
int main(int argc, char **argv) try {
    using namespace treetops;
    using namespace source;
    if (argc != 2) {
        throw std::runtime_error("Specify an output file");
    }
    TIFFSetWarningHandler(nullptr);
    Input data;
    Spectra satellite(oldX, oldY);
    auto model = train(satellite, data.map);
    std::ofstream out(argv[1], std::ios::binary);
    for (int y = 0; y < 409; ++y) {
        for (int x = 0; x < 409; ++x) {
            int k = satellite.at(lidarX + 10 * x, lidarY + 10 * y);
            auto at = [&](int p) { return float(fly::altitude(data.field.values[k + p])); };
            float a = at(0), b = at(1), c = at(N), d = at(N + 1);
            float h = (a + b + c + d) * .25f, dx = (b + d - a - c) * .05f,
                  dy = (c + d - a - b) * .05f;
            float vegetation = clamp(index2(satellite.nir[k], satellite.red[k]));
            float pred =
                h < 1150 && vegetation > .08f ? model.cover(observe(satellite, k, h, dx, dy)) : 0;
            pred *= smooth(1100, 850, h) * smooth(.12f, .4f, vegetation) * smooth(-.2f, 2, h);
            uint16_t code = data.colour.cells[1][k];
            if (std::max({a, b, c, d}) < 0) {
                pred = 0;
            }
            float row[] = {h,
                           dx,
                           dy,
                           float(code >> 12),
                           float((code >> 4) & 15),
                           float(code & 15),
                           float(int(clamp(pred) * 15 + .5f))};
            out.write(reinterpret_cast<char *>(row), sizeof row);
        }
    }
    out.close();
    if (!out) {
        throw std::runtime_error("Output failed");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
