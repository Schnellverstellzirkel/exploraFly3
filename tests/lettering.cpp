#include "lettering.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

int main() {
    using namespace fly::wyvern;
    auto start = std::chrono::steady_clock::now();
    Lettering sheet;
    double ms =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1000;
    for (auto p : sheet.atlas) {
        if (p.light > p.normal || p.normal > p.heavy) {
            return 1;
        }
    }
    double worst = 0;
    for (int g = 0; g < 64; ++g) {
        int offset = 0;
        double reference = 0;
        for (int i = 0; i < sheet.levels; ++i) {
            int w = sheet.width >> i, tile = sheet.tile >> i;
            int base = offset + (g % 8) * tile + (g / 8) * tile * w;
            double sum = 0;
            for (int y = 0; y < tile; ++y) {
                for (int x = 0; x < tile; ++x) {
                    sum += sheet.atlas.at(base + y * w + x).normal;
                }
            }
            double coverage = sum / (tile * tile * 255.);
            int code = 32 + g;
            if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) {
                if (!(coverage > .04 && coverage < .38)) {
                    return 2;
                }
            }
            if (code == ' ' && coverage != 0.) {
                return 3;
            }
            if (!i) {
                reference = coverage;
            }
            worst = std::max(worst, std::abs(reference - coverage));
            offset += w * w;
        }
        if (sheet.atlas.size() != size_t(offset)) {
            return 4;
        }
    }
    printf("Lettering · %zu bytes · %.2f ms generation · max tile coverage drift %.5f\n",
           sheet.atlas.size() * sizeof(Lettering::Ink), ms, worst);
    auto label = [&](std::initializer_list<int> glyphs, double pitch) {
        double sum = 0;
        for (auto c : glyphs) {
            int base = (c - 32) % 8 * sheet.tile + (c - 32) / 8 * sheet.tile * sheet.width;
            for (int j = 0; j < sheet.tile; ++j) {
                for (int i = 0; i < sheet.tile; ++i) {
                    auto ink = sheet.atlas.at(base + i + j * sheet.width);
                    sum += ink.normal;
                }
            }
        }
        return sum / (255. * 16. * 10. * glyphs.size() * pitch);
    };
    double numbers = label({35, 36, 35}, 7.05);
    double navy = label({38, 59, 60, 61, 62, 32, 63, 61, 64, 60}, 7.60);
    double serial = label({64, 91, 36, 92, 93}, 7.60);
    printf("Integrated ink · 272 %.6f · ROYAL NAVY %.6f · VZ749 %.6f\n", numbers, navy, serial);
    if (std::abs(numbers - .34858) > .0001 || std::abs(navy - .30297) > .0001 ||
        std::abs(serial - .32291) > .0001) {
        return 6;
    }
    return worst < .002 ? 0 : 5;
}
