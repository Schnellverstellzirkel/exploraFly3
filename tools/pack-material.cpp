// Convert registered material channels to one small, mip-filtered surface field.
#include "material-pack.hpp"
using namespace material;

int main(int argc, char **argv) try {
    if (argc != 6) {
        return 2;
    }
    auto color = readPlane(argv[1]), normal = readPlane(argv[2]), ao = readPlane(argv[3]),
         height = readPlane(argv[4]);
    std::vector<Pixel> data(N * N);
    double average = 0;
    for (int i = 0; i < N * N; i++) {
        int j = i * 3;
        double l = (.2126 * color[j] + .7152 * color[j + 1] + .0722 * color[j + 2]) / 255.;
        double r = std::pow((l + .055) / 1.055, 2.4) * std::pow(ao[j] / 255., .72);
        data[i] = {double(normal[j]), double(normal[j + 1]), r, double(height[j])};
        average += r / (N * N);
    }
    return writeMaterial(data, average, argv[5]);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
