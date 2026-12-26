// Distil the surface relief from two CC0 finishes. Density and finish
// have units independent of the livery, which lives in the hull shader.
#include "material-pack.hpp"
using namespace material;

int main(int argc, char **argv) try {
    if (argc != 9) {
        return 2;
    }
    const auto a = readPlane(argv[1]), b = readPlane(argv[2]), c = readPlane(argv[3]);
    const auto peel = readPlane(argv[4]), scratches = readPlane(argv[5]), wear = readPlane(argv[6]),
               metal = readPlane(argv[7]);
    std::vector<Pixel> data(N * N);
    double average = 0, energy = 0;
    for (int i = 0; i < N * N; i++) {
        int j = i * 3;
        auto slope = [&](int k) {
            double x = (a[j + k] - 127.51) / std::max(72., a[j + 2] - 127.5);
            double y = (scratches[j + k] - 127.51) / std::max(72., scratches[j + 2] - 127.5);
            return std::clamp(.65 * x + .27 * y, -.18, .18);
        };
        double u = slope(0), v = slope(1);
        double grain = (.2126 * c[j] + .7152 * c[j + 1] + .0722 * c[j + 2]) / 45.62;
        double stain = (.2126 * peel[j] + .7152 * peel[j + 1] + .0722 * peel[j + 2]) / 105.2;
        double exposed = metal[j] / 255.;
        double response =
            std::clamp((.55 + .45 * grain) * (.58 + .42 * stain) * (1 - .13 * exposed), .50, 1.56);
        double rough = std::clamp(
            .35 + .0035 * (b[j] - 165.54) + .0027 * (wear[j] - 53.2) - .026 * exposed, .245, .44);
        double m = rough * rough;
        // E[alpha²+|s|²] is linear. Subtract |E[s]|² only after the hardware
        // has evaluated the footprint so transitions between mips stay valid.
        data[i] = {128. + 560. * u, 128. + 560. * v, response, 3200. * (m * m + u * u + v * v)};
        average += response / (N * N);
        energy += (u * u + v * v) / (N * N);
    }
    printf("RMS slope %.6f\n", std::sqrt(energy));
    return writeMaterial(data, average, argv[8]);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
