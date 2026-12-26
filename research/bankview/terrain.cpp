// DTM 10 prior adapted from ©Kartverket, CC BY 4.0. See README.md.
// PixelIsPoint tiles. South is on the 10 m game lattice. North is displaced
// by 5 m in both axes, so average four source nodes per game vertex.
#include "../../tools/survey-input.hpp"
#include <cstdio>

int main(int argc, char **argv) try {
    using namespace source;
    if (argc != 4) {
        throw std::invalid_argument("bank-terrain 6804-4.tif 6904-3.tif prior.f32");
    }
    TIFFSetWarningHandler(nullptr);
    Raster prior(N * N);
    // E399960 N6874520 is the south-west vertex.
    tile<float>(argv[1], 5041, 128, 16, 1, 16 + N, 2569,
                [&](int i, int j, const float *row, int count) {
                    std::copy_n(row, count, &prior[(2568 - j) * N + i - 16]);
                });
    constexpr int first = 2529, last = 2567, top = 7568;
    Raster north((N - first + 1) * (N + 1));
    tile<float>(argv[2], 5042, 128, 16, top - N + 1, 17 + N, top - first + 2,
                [&](int i, int j, const float *row, int count) {
                    std::copy_n(row, count, &north[(top - first + 1 - j) * (N + 1) + i - 16]);
                });
    double maxGap = 0.;
    for (int j = first; j < N; ++j) {
        double t = std::min(1., (j - first) / double(last - first));
        t *= t * (3. - 2. * t);
        for (int i = 0; i < N; ++i) {
            auto h = &north[(j - first) * (N + 1) + i];
            double z = (double(h[0]) + h[1] + h[N + 1] + h[N + 2]) * .25;
            auto &a = prior[j * N + i];
            if (j <= last) {
                maxGap = std::max(maxGap, std::abs(z - a));
            }
            a = float(std::lerp(double(a), z, t));
        }
    }
    if (std::any_of(prior.begin(), prior.end(), [](float z) { return !(z >= -20 && z <= 2500); })) {
        throw std::runtime_error("Invalid DTM samples");
    }
    printf("Tafjord DTM prior · maximum difference within overlap %.2f m\n", maxGap);
    auto out = std::fopen(argv[3], "wb");
    if (!out) {
        throw std::runtime_error("Cannot write DTM prior");
    }
    size_t written = std::fwrite(prior.data(), sizeof(float), prior.size(), out);
    if (std::fclose(out) || written != prior.size()) {
        throw std::runtime_error("Truncated DTM prior");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
