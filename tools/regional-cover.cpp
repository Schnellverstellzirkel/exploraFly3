// Derive a material-control field from surface reflectance.
// Contains modified Copernicus Sentinel data 2026. See research/regions/README.md.
#include "regional-source.hpp"
#include <array>
#include <cstdio>
#include <string>
#include <zstd.h>

namespace {
using namespace regional;
constexpr int side = gridSide / 2;

struct Strip {
    std::string scene;
    int e, n;
    int left, top, w, h; // Requested pixel window in a 10 m Sentinel-2 tile.
};

// Apply a finite-area filter to each sensor band before taking any ratios.
// Average 20 m over the 10 m sensor pixel grid, conserving constants and ramps.
// The small residual MGRS rotation affects the footprint only, never its centre.
float mean20(const Survey &r, double x, double y) {
    int i = int(x + .5), j = int(y + .5);
    float u = float(.5 * (x - i)), v = float(.5 * (y - j));
    auto row = [&](int q) {
        auto p = r.z.data() + q * r.w + i;
        return (.25f - u) * p[-1] + .5f * p[0] + (.25f + u) * p[1];
    };
    return (.25f - v) * row(j - 1) + .5f * row(j) + (.25f + v) * row(j + 1);
}

std::vector<float> band(const std::string &folder, const std::string &name,
                        const std::vector<Strip> &strips, const Projection<side> &points) {
    std::vector<float> data(points.size(), -1.);
    for (const auto &[scene, e, n, left, top, w, h] : strips) {
        auto path = folder + "/" + scene + "-" + name + ".tif";
        auto img = readSurvey<uint16_t>(path.c_str(), 10980, 10980, left, top, w, h);
        for (size_t p = 0; p < points.size(); ++p) {
            auto q = points[p];
            double x = (q.e - e) * .1 - .5 - left;
            double y = (n - q.n) * .1 - .5 - top;
            if (x < .5 || x >= w - 1.5 || y < .5 || y >= h - 1.5) {
                continue;
            }
            float v = mean20(img, x, y);
            if (data[p] < 0.) {
                data[p] = v;
            } else {
                // Blend the common edge of products from the same orbit.
                float weight = float(std::clamp(std::min({x, y, w - x, h - y}) / 128., 0., 1.));
                data[p] = std::lerp(data[p], v, weight);
            }
        }
    }
    auto [lo, hi] = std::minmax_element(data.begin(), data.end());
    std::printf("Band %s · %.1f … %.1f DN\n", name.c_str(), *lo, *hi);
    if (*lo < 0.) {
        throw std::runtime_error("Regional survey gap");
    }
    return data;
}

void encode(const std::string &name, const std::vector<uint8_t> &data) {
    std::vector<uint8_t> out(ZSTD_compressBound(data.size()));
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> ctx(ZSTD_createCCtx(), ZSTD_freeCCtx);
    if (!ctx || ZSTD_isError(ZSTD_CCtx_setParameter(ctx.get(), ZSTD_c_checksumFlag, 1)) ||
        ZSTD_isError(ZSTD_CCtx_setParameter(ctx.get(), ZSTD_c_compressionLevel, 9))) {
        throw std::runtime_error("Regional zstd setup failed");
    }
    auto count = ZSTD_compress2(ctx.get(), out.data(), out.size(), data.data(), data.size());
    if (ZSTD_isError(count)) {
        throw std::runtime_error("Regional zstd encode failed");
    }
    auto file = std::fopen(name.c_str(), "wb");
    if (!file || std::fwrite(out.data(), 1, count, file) != count || std::fclose(file)) {
        throw std::runtime_error("Failed to save regional cover");
    }
    std::printf("%s · %zu bytes\n", name.c_str(), count);
}

struct Reflectance {
    double n{}, x{}, y{}, xx{}, xy{}, yy{};
    double beta{}, mean{}, sigma{};

    void add(double u, double v) {
        ++n;
        x += u;
        y += v;
        xx += u * u;
        xy += u * v;
        yy += v * v;
    }

    void close() {
        double variance = n * xx - x * x;
        if (n < 1000 || variance < 1.e-6) {
            return;
        }
        beta = (n * xy - x * y) / variance;
        sigma = std::sqrt(std::max(0., n * yy - y * y - beta * beta * variance)) / n;
        mean = y / n - beta * x / n + .5 * sigma * sigma;
    }
};

// L2A already includes topographic correction. Estimate remaining correlation
// with illumination in homogeneous vegetation classes. Keep the per-pixel
// departure from its class mean, then relight under the simulation sun.
void albedo(const std::string &name, const std::vector<uint16_t> &heights,
            const std::vector<float> &red, const std::vector<float> &green,
            const std::vector<float> &blue, const std::vector<float> &nir,
            std::vector<uint8_t> &output) {
    std::vector<float> z(fly::gridArea);
    auto file = std::fopen(name.c_str(), "rb");
    if (!file || std::fread(z.data(), sizeof(float), z.size(), file) != z.size() ||
        std::fclose(file)) {
        throw std::runtime_error("Missing native surface for illumination correction");
    }
    constexpr double el = 53.270033 / degrees, az = 161.942156 / degrees;
    double se = std::sin(el), ce = std::cos(el);
    double sx = std::sin(az) * ce, sy = std::cos(az) * ce;
    std::array<Reflectance, 10> plant{};

    struct Pixel {
        float c, value, group;
    };

    std::vector<Pixel> pixels(side * side);
    for (int j = 2; j < side - 2; ++j) {
        for (int i = 2; i < side - 2; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            if (heights[l] <= 2048) {
                continue;
            }
            double index = double(nir[k] - red[k]) / std::max(1., double(nir[k] + red[k]));
            if (index < .45) {
                continue;
            }
            double dx = (z[l - 2] - z[l + 2]) * .025,
                   dy = (z[l - 2 * gridSide] - z[l + 2 * gridSide]) * .025;
            double cosI = (sx * dx + sy * dy + se) / std::sqrt(1. + dx * dx + dy * dy);
            // Rec.709 luminance after the measured grass MSI to D65 transform.
            // See research/plots/colour.py for independent spectral validation.
            double value =
                (.13259019 * red[k] + .63259585 * green[k] + .23481389 * blue[k]) * .0001;
            double y = std::log(std::clamp(value, .015, .15));
            double cell = std::clamp(20. * (index - .475), 0., 9.);
            if (cosI >= .4 && value > .015 && value < .15 && z[l] > 2.) {
                plant[size_t(cell + .5)].add(cosI - se, y);
            }
            pixels[k] = {float(std::max(.4, cosI) - se), float(y), float(cell)};
        }
    }
    for (auto &bin : plant) {
        bin.close();
    }
    for (size_t k = 0; k < pixels.size(); ++k) {
        auto [c, y, group] = pixels[k];
        double gain = 1.;
        if (y < 0.) {
            int i = int(group);
            auto &a = plant[i], &b = plant[std::min(i + 1, 9)];
            auto residual = [&](const Reflectance &f) {
                return std::clamp(y - f.mean - f.beta * c, -2.5 * f.sigma, 2.5 * f.sigma);
            };
            gain = std::exp(std::lerp(residual(a), residual(b), double(group - i)));
        }
        output[2 * k + 1] = uint8_t(4 * std::clamp(std::lround(32. * gain), 0l, 63l));
    }
}

void compose(const std::string &id, const std::string &path) {
    auto h = fly::loadHeights((path + "/" + id + ".efh").c_str());
    Projection<side> points({57.570, -6.352}, 29);
    const std::vector<Strip> strips{
        {"S2A_29VPD_20260715_0_L2A", 600000, 6400020, 3072, 0, 5120, 4096},
        {"S2A_29VPE_20260715_0_L2A", 600000, 6500040, 3072, 9216, 5120, 1764}};
    auto r = band(path, "B04", strips, points), ir = band(path, "B08", strips, points);
    auto b = band(path, "B02", strips, points), g = band(path, "B03", strips, points);
    std::vector<uint8_t> output(2 * points.size());
    albedo(path + "/" + id + ".f32", h, r, g, b, ir, output);

    struct Stats {
        double n = 0., r = 0., g = 0., b = 0., nir = 0., h = 0.;
    } bins[20];

    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            if (h[l] <= 2048) {
                continue;
            }
            double index = std::max(0., double(ir[k] - r[k]) / std::max(1., double(ir[k] + r[k])));
            auto &a = bins[std::min(19, int(index * 20))];
            a.n += 1;
            a.r += r[k];
            a.g += g[k];
            a.b += b[k];
            a.nir += ir[k];
            a.h += fly::altitude(h[l]);
            int code = int(std::lround(63 * index));
            output[2 * k] = uint8_t((code << 2) | (code >> 4));
        }
    }
    for (int i = 0; i < 20; i++) {
        auto a = bins[i];
        if (a.n < 1) {
            continue;
        }
        std::printf("%.2f · %7d cells  mean RGB %4.0f %4.0f %4.0f NIR %4.0f h %5.1f\n", i * .05,
                    int(a.n), a.r / a.n, a.g / a.n, a.b / a.n, a.nir / a.n, a.h / a.n);
    }
    encode(path + "/regional-" + id + ".zst", output);
}

// Two independent channels explain most of the dry-sand and clay variation.
// Evaluate green reconstruction and the storage quantizer together in linear
// RGB, over the complete emergent region rather than a single test view.
void dunes(const std::string &path) {
    auto h = fly::loadHeights((path + "/dunes.efh").c_str());
    Projection<side> points({-24.720, 15.360}, 33);
    const std::vector<Strip> strips{
        {"S2A_33JWN_20261221_1_L2A", 499980, 7300000, 1024, 1024, 5120, 5120}};
    // Check the dry-basin assumption used by Lakes::find against the
    // registered Sentinel scene classification, before fitting materials.
    auto source = path + "/" + strips[0].scene + "-SCL.tif";
    auto scene = readSurvey<uint8_t>(source.c_str(), 5490, 5490, 512, 512, 2560, 2560);
    for (size_t p = 0; p < points.size(); ++p) {
        auto q = points[p];
        int x = int((q.e - 499980.) / 20.) - 512, y = int((7300000. - q.n) / 20.) - 512;
        if (scene.z.at(size_t(y) * scene.w + x) != 5) {
            throw std::runtime_error("Desert scene contains non-bare cover");
        }
    }
    std::printf("Dry basins · all %zu samples are SCL class 5\n", points.size());
    auto r = band(path, "B04", strips, points);
    auto g = band(path, "B03", strips, points);
    auto b = band(path, "B02", strips, points);
    std::vector<uint8_t> output(2 * points.size());
    size_t cells = 0;
    double error = 0.;
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            if (h[l] < 2048 - 16 * 16) {
                continue;
            }
            // White-preserving ASTER MSI to linear D65 transform.
            double x = (.77099 * r[k] + .46689 * g[k] - .23788 * b[k]) * .0001;
            double y = (-.02983 * r[k] + .75457 * g[k] + .27526 * b[k]) * .0001;
            double z = (-.04955 * r[k] - .54577 * g[k] + 1.59533 * b[k]) * .0001;
            auto code = [](double u) {
                return uint8_t(2 * std::clamp(std::lround(128. * u), 0l, 127l));
            };
            output[2 * k] = code(x / .625);
            output[2 * k + 1] = code(z / .3125);
            double X = output[2 * k] * (.625 / 256.), Z = output[2 * k + 1] * (.3125 / 256.);
            double Y = .3559264 * X + .9201833 * Z - .00649912;
            error += (x - X) * (x - X) + (y - Y) * (y - Y) + (z - Z) * (z - Z);
            ++cells;
        }
    }
    double rms = std::sqrt(error / (3. * cells));
    std::printf("Sand and clay · %zu cells · visible RGB projection RMS %.6f\n", cells, rms);
    if (!(rms < .004)) {
        throw std::runtime_error("Regional color model outside tolerance");
    }
    encode(path + "/regional-dunes.zst", output);
}

// Use the measured spectral response for these iron-rich sediments. The
// additional curved segment at low red reflectance accommodates riparian
// vegetation without a third channel or a discontinuous class lookup.
struct Sediment {
    float r{}, g{}, b{}, confidence{}, z{};
};

double canyonGreen(double r, double b) {
    double dark = std::max(0., .20 - r);
    return .38365777 * r + .80772391 * b - .00842866 + dark * (.07745606 + 1.03960321 * dark);
}

void canyon(const std::string &path) {
    Projection<side> points({38.259, -109.987}, 12);
    const std::vector<Strip> strips{
        {"S2A_12SWH_20260629_0_L2A", 499980, 4300020, 6144, 4096, 4836, 5120}};
    auto r = band(path, "B04", strips, points), ir = band(path, "B08", strips, points);
    auto g = band(path, "B03", strips, points), b = band(path, "B02", strips, points);
    auto h = fly::loadHeights((path + "/canyon.efh").c_str());
    std::vector<float> z(fly::gridArea);
    auto file = std::fopen((path + "/canyon.f32").c_str(), "rb");
    if (!file || std::fread(z.data(), sizeof(float), z.size(), file) != z.size() ||
        std::fclose(file)) {
        throw std::runtime_error("Missing native surface for canyon registration");
    }
    std::vector<Sediment> sensor(points.size());
    constexpr double el = 68.547273 / degrees, az = 129.820901 / degrees;
    double sx = std::sin(az) * std::cos(el), sy = std::cos(az) * std::cos(el), sz = std::sin(el);
    // Surface reflectance on a shadowed talus often resembles live foliage.
    // Test the *acquisition* sun on the full-resolution survey, independently
    // of the current render sun. The steps run across grid cells in metres.
    double peak = *std::max_element(z.begin(), z.end());
    auto shadowed = [&](int i, int j, double floor) {
        double x = i + .5, y = j + .5;
        const double east = std::sin(az), north = std::cos(az), rise = 10. * std::tan(el);
        for (double ray = floor + rise; ray < peak; ray += rise) {
            x += east;
            y += north;
            if (x < 0. || y < 0. || x >= gridSide - 1 || y >= gridSide - 1) {
                break;
            }
            int k = int(y) * gridSide + int(x);
            auto row = [&](int q) { return std::lerp(z[q], z[q + 1], x - int(x)); };
            if (std::lerp(row(k), row(k + gridSide), y - int(y)) > ray) {
                return true;
            }
        }
        return false;
    };
    for (int j = 1; j < side - 1; ++j) {
        for (int i = 1; i < side - 1; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            auto &a = sensor[k];
            a.z = z[l];
            a.r = float((.77099 * r[k] + .46689 * g[k] - .23788 * b[k]) * .0001);
            a.g = float((-.02983 * r[k] + .75457 * g[k] + .27526 * b[k]) * .0001);
            a.b = float((-.04955 * r[k] - .54577 * g[k] + 1.59533 * b[k]) * .0001);
            double dx = (z[l - 2] - z[l + 2]) * .025,
                   dy = (z[l - 2 * gridSide] - z[l + 2 * gridSide]) * .025;
            double c = (sx * dx + sy * dy + sz) / std::sqrt(1. + dx * dx + dy * dy);
            if (g[k] >= ir[k] || a.r < .025 || a.r > .50 || a.b > .27 || a.z < 0. ||
                shadowed(i * 2, j * 2, a.z)) {
                continue;
            }
            a.confidence = float(std::clamp((c - .15) / .45, 0., 1.));
        }
    }
    double error = 0.;
    size_t cells = 0, partial = 0;
    std::vector<uint8_t> output(2 * points.size());
    for (int j = 1; j < side - 1; ++j) {
        for (int i = 1; i < side - 1; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            if (h[l] < 2048 - 16 * 16) {
                continue;
            }
            auto a = sensor[k];
            if (a.confidence < 1.) {
                // Correct only low-confidence geometry and shadow outliers.
                // Neighbours at the same stratigraphic height get preference.
                double R = 0., G = 0., B = 0., W = 0.;
                for (int y = std::max(1, j - 6); y <= std::min(side - 2, j + 6); ++y) {
                    for (int x = std::max(1, i - 6); x <= std::min(side - 2, i + 6); ++x) {
                        const auto &s = sensor[y * side + x];
                        if (s.confidence <= 0.) {
                            continue;
                        }
                        double dz = s.z - a.z;
                        double d = 1. + .25 * ((x - i) * (x - i) + (y - j) * (y - j)) +
                                   dz * dz / (20. * 20.);
                        double w = s.confidence / (d * d);
                        R += s.r * w;
                        G += s.g * w;
                        B += s.b * w;
                        W += w;
                    }
                }
                if (W > 0.) {
                    a.r = std::lerp(float(R / W), a.r, a.confidence);
                    a.g = std::lerp(float(G / W), a.g, a.confidence);
                    a.b = std::lerp(float(B / W), a.b, a.confidence);
                }
                ++partial;
            }
            // Orthogonal projection onto the fitted spectral surface.
            double dr = .38365777 - (a.r < .20 ? .07745606 + 2. * 1.03960321 * (.20 - a.r) : 0.);
            double db = .80772391;
            double residual = (a.g - canyonGreen(a.r, a.b)) / (1. + dr * dr + db * db);
            auto code = [](double v) {
                return uint8_t(2 * std::clamp(std::lround(128. * v), 0l, 127l));
            };
            output[2 * k] = code((a.r + dr * residual) / .5);
            output[2 * k + 1] = code((a.b + db * residual) / .25);
            double x = output[2 * k] * (.5 / 256.), zz = output[2 * k + 1] * (.25 / 256.);
            double y = canyonGreen(x, zz);
            error += (a.r - x) * (a.r - x) + (a.g - y) * (a.g - y) + (a.b - zz) * (a.b - zz);
            ++cells;
        }
    }
    double rms = std::sqrt(error / (3. * cells));
    std::printf("Sediment · %zu cells, %zu low confidence · visible RGB projection RMS %.6f\n",
                cells, partial, rms);
    if (!(rms < .006)) {
        throw std::runtime_error("Regional color model outside tolerance");
    }
    encode(path + "/regional-canyon.zst", output);
}

void tundra(const std::string &path) {
    Projection<side> points({64.091, -17.205}, 27);
    const std::string name = "S2B_27WXM_20260825_0_L2A";
    const std::vector<Strip> strips{{name, 600000, 7200000, 6144, 6144, 4836, 4836}};
    auto r = band(path, "B04", strips, points), ir = band(path, "B08", strips, points);
    auto g = band(path, "B03", strips, points), b = band(path, "B02", strips, points);
    auto swir = readSurvey<uint16_t>((path + "/" + name + "-B11.tif").c_str(), 5490, 5490, 3072,
                                     3072, 2418, 2418);
    auto h = fly::loadHeights((path + "/tundra.efh").c_str());
    std::vector<float> z(fly::gridArea);
    auto file = std::fopen((path + "/tundra.f32").c_str(), "rb");
    if (!file || std::fread(z.data(), sizeof(float), z.size(), file) != z.size() ||
        std::fclose(file)) {
        throw std::runtime_error("Missing native surface for glacier registration");
    }

    struct Facies {
        float cover{}, light{}, elevation{}, valid{};
    };

    std::vector<Facies> survey(points.size());
    auto ramp = [](double a, double upper, double value) {
        double t = std::clamp((value - a) / (upper - a), 0., 1.);
        return t * t * (3. - 2. * t);
    };
    constexpr double el = 35.99070278 / degrees, az = 171.05421888 / degrees;
    double sx = std::sin(az) * std::cos(el), sy = std::cos(az) * std::cos(el), sz = std::sin(el);
    for (int j = 1; j < side - 1; ++j) {
        for (int i = 1; i < side - 1; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            auto q = points[k];
            double w =
                swir.at((q.e - 600000.) * .05 - .5 - 3072., (7200000. - q.n) * .05 - .5 - 3072.);
            double ndsi = (g[k] - w) / (g[k] + w + 1.);
            double ndvi = (ir[k] - r[k]) / (ir[k] + r[k] + 1.);
            double green = ramp(.09, .73, ndvi);
            double ice = ramp(.17, .79, ndsi);
            // No visible blue tint is injected into bright snow. Retain the
            // surveyed visible intensity independently from both indices.
            double light = .0001 * (.139 * r[k] + .6 * g[k] + .261 * b[k]);
            double dx = (z[l - 2] - z[l + 2]) * .025,
                   dy = (z[l - 2 * gridSide] - z[l + 2 * gridSide]) * .025;
            double c = (sx * dx + sy * dy + sz) / std::sqrt(1. + dx * dx + dy * dy);
            auto &a = survey[k];
            a.elevation = z[l];
            a.cover = float(green - ice);
            a.light = float(std::clamp(light, .012, .94));
            a.valid =
                float(ramp(.02, .31, c) * ramp(.003, .018, light) * (1. - ramp(.95, 1.25, light)));
        }
    }
    std::vector<uint8_t> output(2 * points.size());
    double error = 0.;
    size_t cells = 0, partial = 0, frozen = 0, moss = 0;
    for (int j = 1; j < side - 1; ++j) {
        for (int i = 1; i < side - 1; ++i) {
            int k = j * side + i, l = 2 * (j * gridSide + i);
            if (h[l] < 2048 - 16 * 16) {
                continue;
            }
            auto a = survey[k];
            if (a.valid < 1.) {
                // Preserve explicit shadows only in the deferred lighting pass.
                // Replace unreliable measurements along local height contours.
                double C = 0., L = 0., W = 0.;
                for (int y = std::max(1, j - 6); y <= std::min(side - 2, j + 6); ++y) {
                    for (int x = std::max(1, i - 6); x <= std::min(side - 2, i + 6); ++x) {
                        auto &s = survey[y * side + x];
                        double dh = (s.elevation - a.elevation) / 20.;
                        double d = 1. + (i - x) * (i - x) + (j - y) * (j - y) + dh * dh;
                        double w = s.valid / (d * d);
                        W += w;
                        C += w * s.cover;
                        L += w * s.light;
                    }
                }
                double prior = ramp(840., 1210., a.elevation);
                a.cover = std::lerp(float(W > 1.e-6 ? C / W : -prior), a.cover, a.valid);
                a.light =
                    std::lerp(float(W > 1.e-6 ? L / W : .051 + .46 * prior), a.light, a.valid);
                ++partial;
            }
            output[2 * k] = uint8_t(std::lround(128. + 127. * a.cover));
            output[2 * k + 1] = uint8_t(std::lround(255. * std::sqrt(a.light)));
            double t = output[2 * k + 1] / 255.;
            error += (t * t - a.light) * (t * t - a.light);
            frozen += a.cover < -.5;
            moss += a.cover > .5;
            ++cells;
        }
    }
    double rms = std::sqrt(error / cells);
    std::printf("Glacier · %zu cells, %zu recovered, %zu ice, %zu green · optical RMS %.6f\n",
                cells, partial, frozen, moss, rms);
    if (!(rms < .002)) {
        throw std::runtime_error("Glacier optical encoding outside tolerance");
    }
    encode(path + "/regional-tundra.zst", output);
}

} // namespace

int main(int argc, char **argv) try {
    TIFFSetWarningHandler(nullptr);
    if (argc != 3) {
        return 2;
    }
    std::string_view id = argv[1];
    if (id == "skye") {
        compose(argv[1], argv[2]);
    } else if (id == "dunes") {
        dunes(argv[2]);
    } else if (id == "canyon") {
        canyon(argv[2]);
    } else if (id == "tundra") {
        tundra(argv[2]);
    } else {
        return 2;
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
