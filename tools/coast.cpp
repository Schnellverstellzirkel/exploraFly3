#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace {
double lattice(int x, int y) {
    uint32_t v = uint32_t(x) * 0x9e3779b9u + uint32_t(y) * 0x85ebca77u;
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v * (2. / 4294967295.) - 1;
}

double ease(double t) {
    t = std::clamp(t, 0., 1.);
    return t * t * (3 - 2 * t);
}

double noise(double x, double y) {
    int i = int(std::floor(x)), j = int(std::floor(y));
    double u = ease(x - i), v = ease(y - j);
    return std::lerp(std::lerp(lattice(i, j), lattice(i + 1, j), u),
                     std::lerp(lattice(i, j + 1), lattice(i + 1, j + 1), u), v);
}

double warp(double x, double y) {
    double f = 0, amp = 2200;
    for (int oct = 0; oct < 7; oct++) {
        f += amp * noise(x, y);
        double tx = 1.61 * x + 1.23 * y + 31;
        y = -1.23 * x + 1.61 * y - 21;
        x = tx;
        amp *= .51;
    }
    return f;
}

// Keep the centre untouched. Pull only the outer belt down to a submerged
// shelf. The warp falls to zero before the border where adjacent tiles meet.
double mainland(double x, double y, double h) {
    constexpr double extent = 20480;
    double x2 = x * x / (extent * extent), y2 = y * y / (extent * extent);
    double margin = extent * (1 - std::sqrt(std::sqrt(x2 * x2 + y2 * y2)));
    if (margin <= 350) {
        return -112;
    }
    if (margin >= 9800) {
        return h;
    }
    double amp = ease((margin - 350) / 3100) * ease((9800 - margin) / 4800);
    double d = margin + amp * warp((x - 11900) * .00015625, (y + 37100) * .00015625);
    double a = ease((d - 800) / 5900);
    return std::lerp(-112., h, a);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 3 && argc != 4) {
        return 2;
    }
    double level = argc == 4 ? std::atof(argv[3]) : 2.5;
    constexpr int n = 4096;
    auto file = fopen(argv[1], "rb");
    std::vector<float> raw(n * n);
    if (!file || fread(raw.data(), sizeof(float), raw.size(), file) != raw.size() ||
        fgetc(file) != EOF) {
        throw std::runtime_error("Need a 4096² height grid");
    }
    fclose(file);
    std::vector<uint16_t> grid(raw.size());
    size_t land = 0;
    double maxError = 0, peak = -1e6;
    for (int j = 0; j < n; j++) {
        for (int i = 0; i < n; i++) {
            auto p = j * n + i;
            double x = 10 * (i - n / 2), y = 10 * (j - n / 2);
            double h = mainland(x, y, raw[p] - level);
            if (!std::isfinite(h) || h < -128 || h > 3967.93) {
                throw std::runtime_error("Invalid altitude");
            }
            if ((i == 0 || j == 0 || i == n - 1 || j == n - 1) && h != -112) {
                throw std::runtime_error("Exposed edge");
            }
            grid[p] = uint16_t(std::lround((h + 128) * 16));
            maxError = std::max(maxError, std::abs(grid[p] * .0625 - 128 - h));
            peak = std::max(peak, h);
            land += grid[p] > 2048;
        }
    }
    auto out = fopen(argv[2], "wb");
    if (!out || fwrite(grid.data(), sizeof(uint16_t), grid.size(), out) != grid.size() ||
        fclose(out)) {
        throw std::runtime_error("Can't save coastline");
    }
    printf("Island · %.2f km² emergent · %.2f m peak · %.6f m maximum quantization\n", land * .0001,
           peak, maxError);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
