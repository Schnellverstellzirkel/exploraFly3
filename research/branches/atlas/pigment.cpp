// Cross products for the Sentinel-2 log green/red regression in succession.md.
#include "read_pack.hpp"
#include "../../../tools/survey-input.hpp"
#include <cstdio>

int main() try {
    TIFFSetWarningHandler(nullptr);
    constexpr int side = 2564, n = source::N;
    auto classes = fly::readPack("assets/species.zst", side * side / 2, true);
    double products[8][8]{};
    int eligible = 0;
    for (int region = 0; region < 2; ++region) {
        auto codes = fly::readPack(region ? "assets/olden.veg" : "assets/fjord.veg", n * n * 2,
                                   true);
        source::Spectra image(region ? source::oldX : source::fjordX,
                              region ? source::oldY : source::fjordY);
        for (int i = 0; i < n * n; ++i) {
            int code = codes[2 * i] | (codes[2 * i + 1] << 8);
            int cover = code >> 12, index = (code >> 4) & 15, value = code & 15;
            if (cover < 3 || !image.green[i] || !image.red[i] || eligible++ % 4) {
                continue;
            }
            double ratio = std::log(double(image.green[i]) / image.red[i]);
            if (cover < 8 || index < 7 || index > 14 || value < 2 || value > 8 || ratio <= -.4 ||
                ratio >= 1.6) {
                continue;
            }
            int x = (10 * (i % n) + 5 + (region ? 0 : 8)) / 16 + 2;
            int y = (10 * (i / n) + 5 + (region ? 8 : 0)) / 16 + 2;
            int k = x + side * (y + side * region);
            int type = (classes[k / 4] >> (2 * (k % 4))) & 3;
            double sample[]{1., index - 11., cover - 12., value - 4., double(type == 1),
                            double(type == 2), double(type == 3), ratio};
            for (int a = 0; a < 8; ++a) {
                for (int b = 0; b < 8; ++b) {
                    products[a][b] += sample[a] * sample[b];
                }
            }
        }
    }
    for (auto &row : products) {
        for (double value : row) {
            std::printf("%.16g ", value);
        }
        std::puts("");
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
