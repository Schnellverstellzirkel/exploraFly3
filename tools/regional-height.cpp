// Survey origins, terms and reconstruction notes in research/regions/README.md.
#include "regional-source.hpp"
#include "regional-river.hpp"
#include <cstdio>
#include <string_view>

namespace {
using namespace regional;

// NASADEM is integer metres with narrower east-west spacing at high latitude.
// Attenuate radar speckle and 1 m terraces on gentle slopes in *metres*.
// Keep hydro-flattened interiors and very steep basalt faces unchanged.
void moorland(Survey &dem) {
    auto src = dem.z;
    int w = dem.w;
    for (int j = 1; j < dem.h - 1; ++j) {
        for (int i = 2; i < w - 2; ++i) {
            int k = j * w + i;
            auto a = src.data() + k;
            if (*a == 0 || (*a == a[-1] && *a == a[1] && *a == a[w] && *a == a[-w])) {
                continue;
            }
            double dx = (a[1] - a[-1]) / 33.25, dy = (a[w] - a[-w]) / 61.86;
            double s2 = dx * dx + dy * dy;
            auto row = [&](int y) {
                auto p = a + y * w;
                return .356 * p[0] + .24 * (p[1] + p[-1]) + .082 * (p[2] + p[-2]);
            };
            double avg = .646 * row(0) + .177 * (row(1) + row(-1));
            dem.z[k] = float(*a + (avg - *a) * (.15 / (.15 + s2)));
        }
    }
}

template <typename F> std::vector<float> project(F sampleAt) {
    std::vector<float> z(fly::gridArea);
    for (int j = 0; j < gridSide; j++) {
        double y = gridStep * (j - gridSide / 2);
        for (int i = 0; i < gridSide; i++) {
            double x = gridStep * (i - gridSide / 2);
            double h = sampleAt(x, y);
            if (!std::isfinite(h) || h < -127. || h >= 3967.) {
                throw std::runtime_error("Invalid regional height");
            }
            z[j * gridSide + i] = float(h);
        }
    }
    return z;
}

void skye(const char *file, const char *output) {
    constexpr int top = 860, left = 1060;
    auto dem = readSurvey<int16_t>(file, 3601, 3601, left, top, 2541, 1380);
    moorland(dem);
    Tangent map({57.570, -6.352});
    auto z = project([&](double x, double y) {
        auto p = map(x, y);
        return dem.at((p.lon + 7.) * 3600. - left, (58. - p.lat) * 3600. - top);
    });
    writeSurface(output, z);
}

void tundra(const char *file, const char *output) {
    constexpr int top = 25600, left = 32256;
    auto dem = readSurvey<float>(file, 52002, 37001, left, top, 4608, 4608);
    Tangent map({64.091, -17.205});
    IsN93 local;
    auto range = std::minmax_element(dem.z.begin(), dem.z.end());
    std::printf("Iceland survey · height range %.4f, %.4f m\n", *range.first, *range.second);
    auto z = project([&](double x, double y) {
        auto p = local(map(x, y));
        return dem.at((p.e - 239990.) * .1 - left - .5, (680000. - p.n) * .1 - top - .5);
    });
    writeSurface(output, z);
}

void canyon(const char *westFile, const char *eastFile, const char *green, const char *nir,
            const char *output) {
    // Seamless 1/3 arcsecond USGS grid. Six *area* cells of overlap
    // surround each one-degree tile. Sample the pixel centres.
    constexpr int top = 5632;
    auto west = readSurvey<float>(westFile, 10812, 10812, 8192, top, 2620, 4608);
    auto east = readSurvey<float>(eastFile, 10812, 10812, 0, top, 3072, 4608);
    double delta = 0.;
    for (int y = 0; y < east.h; ++y) {
        for (int x = 0; x < 12; ++x) {
            double d = west.z[y * west.w + west.w - 12 + x] - east.z[y * east.w + x];
            delta = std::max(delta, std::abs(d));
        }
    }
    std::printf("USGS overlap · maximum disagreement %.5f m\n", delta);
    if (delta > .001) {
        throw std::runtime_error("Mismatched USGS survey grids");
    }
    Tangent map({38.259, -109.987});
    auto z = project([&](double x, double y) {
        auto p = map(x, y);
        double u = (p.lon + 110.) * 10800. + 5.5;
        double v = (39. - p.lat) * 10800. + 5.5 - top;
        return u < 5.5 ? west.at(u + 10800. - 8192., v) : east.at(u, v);
    });
    canyonChannel(z, green, nir);
    writeSurface(output, z);
}
} // namespace

int main(int argc, char **argv) try {
    TIFFSetWarningHandler(nullptr);
    if (argc == 4 && std::string_view(argv[1]) == "skye") {
        skye(argv[2], argv[3]);
    } else if (argc == 4 && std::string_view(argv[1]) == "tundra") {
        tundra(argv[2], argv[3]);
    } else if (argc == 7 && std::string_view(argv[1]) == "canyon") {
        canyon(argv[2], argv[3], argv[4], argv[5], argv[6]);
    } else {
        return 2;
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
