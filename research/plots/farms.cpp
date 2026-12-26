#include "footprint.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
using namespace farm;

template <class T>
void writeRaster(const std::filesystem::path &path, const std::vector<T> &raster) {
    auto part = path.string() + ".part";
    std::ofstream out(part, std::ios::binary);
    out.write(reinterpret_cast<const char *>(raster.data()), raster.size() * sizeof(T));
    out.close();
    if (!out) {
        throw std::runtime_error("Can't write native farm survey grid");
    }
    std::filesystem::rename(part, path);
}

// Diagnostic inputs for field usage and access. Native cells are 1 m and
// listed east first, increasing north from E382000 N6846000.
int main(int argc, char **argv) try {
    TIFFSetWarningHandler(nullptr);
    std::filesystem::path dir = argc > 1 ? argv[1] : ".cache/plots";
    Fields field;
    field.connect();
    int groups = field.group(.28f, 12);
    auto model = predict(field);
    std::vector<uint8_t> area(N * N);
    uint64_t sum = 0;
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            int k = y * N + x;
            if (field.confidence[k]) {
                Sample s = evaluate(field, model, x, y);
                area[k] = uint8_t(std::lround(255 * s.coverage));
                sum += area[k];
            }
        }
    }
    writeRaster(dir / "farms.bin", area);
    writeRaster(dir / "faces.bin", field.face);
    {
        source::Canopy canopy;
        writeRaster(dir / "height.bin", canopy.ground);
        writeRaster(dir / "canopy.bin", canopy.cover);
    }
    std::ofstream cores(dir / "farm-cores.tsv");
    for (size_t i = 0; i < field.cores.size(); ++i) {
        const auto &c = field.cores[i];
        if (!model[i].mass) {
            continue;
        }
        cores << 10 * (c.cell % side) + 5 << '\t' << 10 * (c.cell / side) + 5 << '\t' << c.face
              << '\t' << c.group << '\t' << c.purity << '\t' << c.early.growth() << '\t'
              << c.mid.growth() << '\t' << c.summer.growth() << '\t' << c.early.nir << '\t'
              << c.mid.nir << '\t' << c.summer.nir << '\t' << c.rise << '\n';
    }
    cores.close();
    if (!cores) {
        throw std::runtime_error("Can't write farm inference table");
    }
    printf("%d units, area %.2f m²\n", groups, sum / 255.);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
