#include "erosion.hpp"
#include <cstddef>

// Offline evaluation on one square of the 1 m raster, beginning at the
// southwest corner in metres from the first survey vertex. Input grid runs north.
extern "C" void synthesize(const float *grid, int left, int bottom, int side, double shift,
                           double water, int quantize, const double *parameters, float *output) {
    using namespace fly::erosion::detail;
    auto read = [=](int x, int y) {
        double value = grid[y * fly::gridSide + x] - shift;
        return quantize ? std::round(value * 16.) / 16. : value;
    };
    Model m{};
    if (parameters) {
        m = {parameters[0], parameters[1], parameters[2], parameters[3], parameters[4],
             parameters[5], parameters[6], parameters[7], parameters[8]};
    }
    for (int j = bottom / 10; j <= (bottom + side - 1) / 10; j++) {
        for (int i = left / 10; i <= (left + side - 1) / 10; i++) {
            const Cell cell(i, j, read, water);
            const int a = i * 10 - left, b = j * 10 - bottom;
            for (int y = std::max(0, b); y < std::min(side, b + 10); y++) {
                for (int x = std::max(0, a); x < std::min(side, a + 10); x++) {
                    double h = cell.sample((x - a + .5) * .1, (y - b + .5) * .1, m);
                    output[y * side + x] = float(h + shift);
                }
            }
        }
    }
}

extern "C" void derivatives(const float *grid, int left, int bottom, int side, double spacing,
                            double shift, double water, const double *parameters, float *output) {
    using namespace fly::erosion::detail;
    auto read = [=](int x, int y) { return grid[y * fly::gridSide + x] - shift; };
    Model m{};
    if (parameters) {
        m = {parameters[0], parameters[1], parameters[2], parameters[3], parameters[4],
             parameters[5], parameters[6], parameters[7], parameters[8]};
    }
    int q = int(10. / spacing);
    int l = int(left / spacing), b = int(bottom / spacing);
    for (int j = b / q; j <= (b + side - 1) / q; j++) {
        for (int i = l / q; i <= (l + side - 1) / q; i++) {
            const Cell cell(i, j, read, water);
            const int a = i * q - l, c = j * q - b;
            for (int y = std::max(0, c); y < std::min(side, c + q); y++) {
                for (int x = std::max(0, a); x < std::min(side, a + q); x++) {
                    auto h =
                        cell.sample(Jet{(x - a + .5) / q, .1, 0}, Jet{(y - c + .5) / q, 0, .1}, m);
                    int n = (y * side + x) * 3;
                    output[n] = float(h.h + shift);
                    output[n + 1] = float(h.x);
                    output[n + 2] = float(h.y);
                }
            }
        }
    }
}

// Regular grids before any adaptive collapse, anchored at whole DTM vertices.
extern "C" void vertices(const float *grid, int left, int bottom, int side, int divisions,
                         double shift, int quantize, float *output) {
    using namespace fly::erosion::detail;
    auto read = [=](int x, int y) {
        double value = grid[y * fly::gridSide + x] - shift;
        return quantize ? std::round(value * 16.) / 16. : value;
    };
    for (int y = 0; y < side; y += divisions) {
        for (int x = 0; x < side; x += divisions) {
            Cell c(left + x / divisions, bottom + y / divisions, read, 0.);
            for (int j = 0; j < divisions && y + j < side; j++) {
                for (int i = 0; i < divisions && x + i < side; i++) {
                    double z = c.sample(double(i) / divisions, double(j) / divisions);
                    output[(y + j) * side + x + i] = float(z + shift);
                }
            }
        }
    }
}

// Dyadic grids of the analytic normal, with zero displacement at the knots.
extern "C" void grad_vertices(const float *grid, int left, int bottom, int side, int divisions,
                              double shift, float *output) {
    using namespace fly::erosion::detail;
    auto read = [=](int x, int y) { return grid[y * fly::gridSide + x] - shift; };
    for (int y = 0; y < side; y += divisions) {
        for (int x = 0; x < side; x += divisions) {
            Cell c(left + x / divisions, bottom + y / divisions, read, 0.);
            for (int j = 0; j < divisions && y + j < side; j++) {
                for (int i = 0; i < divisions && x + i < side; i++) {
                    auto z = c.sample(Jet{double(i) / divisions, .1, 0},
                                      Jet{double(j) / divisions, 0, .1});
                    int n = (side * (j + y) + i + x) * 2;
                    output[n] = float(z.x);
                    output[n + 1] = float(z.y);
                }
            }
        }
    }
}
