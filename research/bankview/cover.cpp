// Contains modified Copernicus Sentinel data (2018). Height and canopy
// references adapted from ©Kartverket CC BY 4.0. See README.md.
#include "../../tools/cover.hpp"

namespace {
using namespace source;
constexpr int centreE = 420440, centreN = 6895000;
constexpr int south = centreN - 5 * N;

// Both granules are from one overpass. Stitch before reconstructing the
// 20 m samples, so a filter tap across N6900000 can use measured values.
Band mosaic(const std::string &folder, bool june, const std::string &code) {
    const int pitch = code == "B11" ? 20 : 10;
    const int side = 40960 / pitch;
    const int overlap = 80 / pitch;
    Band data(side * side);
    int64_t gap = 0, pairs = 0;
    for (bool north : {false, true}) {
        const int end = ((north ? 7000020 : 6900000) - south) / pitch;
        const int split = (6900000 - south) / pitch;
        const int begin = north ? end - side : 0;
        const int limit = north ? end - split + overlap : end;
        const auto base = folder + (june ? "/S2B_32V" : "/S2A_32V") + (north ? "MQ" : "MP");
        const auto file = base + (june ? "_20180608_1_L2A-" : "_20180726_1_L2A-") + code + ".tif";
        tile<uint16_t>(file, 109800 / pitch, 1024, 0, begin, side, limit,
                       [&](int i, int j, const uint16_t *row, int count) {
                           int y = end - 1 - j;
                           auto *p = &data[y * side + i];
                           if (!north || y >= split) {
                               std::copy_n(row, count, p);
                               return;
                           }
                           int w = 2 * (split - y) - 1;
                           for (int k = 0; k < count; ++k) {
                               if (!row[k]) {
                                   continue;
                               }
                               if (!p[k]) {
                                   p[k] = row[k];
                                   continue;
                               }
                               gap += std::abs(int(p[k]) - int(row[k]));
                               ++pairs;
                               p[k] = (w * int(p[k]) + (2 * overlap - w) * int(row[k]) + overlap) /
                                      (2 * overlap);
                           }
                       });
    }
    if (pairs == 0) {
        throw std::runtime_error("Mosaic seam has no valid overlap");
    }
    std::printf("%s %s · overlap MAE %.3f reflectance codes · %lld shared cells\n",
                june ? "June" : "July", code.c_str(), double(gap) / pairs, (long long)pairs);
    if (pitch == 10) {
        return data;
    }
    // A native 20 m cell centre lies between two 10 m centres. The
    // bilinear weights at each output centre are 9,3,3,1 over sixteen.
    Band fine(N * N);
    for (int y = 0; y < N; ++y) {
        int j = y / 2, t = std::clamp(j + (y % 2 ? 1 : -1), 0, side - 1);
        for (int x = 0; x < N; ++x) {
            int i = x / 2, s = std::clamp(i + (x % 2 ? 1 : -1), 0, side - 1);
            int v = 9 * data[j * side + i] + 3 * data[j * side + s] + 3 * data[t * side + i] +
                    data[t * side + s];
            fine[y * N + x] = uint16_t((v + 8) / 16);
        }
    }
    return fine;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 4) {
        throw std::invalid_argument("bank-cover SOURCE_DIR tafjord.efh tafjord.veg");
    }
    TIFFSetWarningHandler(nullptr);
    Canopy canopy;
    auto model = train(Spectra(oldX, oldY), canopy);
    Spectra july(centreE, centreN, mosaic(argv[1], false, "B03"), mosaic(argv[1], false, "B04"),
                 mosaic(argv[1], false, "B08"), mosaic(argv[1], false, "B11"));
    Spectra june(centreE, centreN, mosaic(argv[1], true, "B03"), {}, {},
                 mosaic(argv[1], true, "B11"));
    generate(argv[2], argv[3], july, june, canopy, model);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
