#include "source.hpp"
#include <cstdio>
#include <numeric>
using namespace farm;

int main() try {
    TIFFSetWarningHandler(nullptr);
    source::Canopy canopy;
    Map<uint32_t> integral(N * N);
    std::array<int, 800> hist{};
    for (int y = 1; y < N; ++y) {
        unsigned sum = 0;
        for (int x = 1; x < N; ++x) {
            int k = N * y + x;
            float z = canopy.ground[k];
            if (z > 30 && z < 38) {
                hist[size_t((z - 30) * 100)]++;
            }
            sum += z < 35.3f;
            integral[k] = sum + integral[k - N];
        }
    }
    for (unsigned j = 0; j < hist.size(); j++) {
        if (hist[j] > 20000) {
            printf("Ground %.2fm x%d\n", 30 + j * .01, hist[j]);
        }
    }
    auto wet = [&](int x, int y, int r) {
        int p = (y - 1) * N + x - 1;
        return float(integral[p + r * N + r] - integral[p - r * N + r] - integral[p + r * N - r] +
                     integral[p - r * N - r]) /
               (4 * r * r);
    };
    for (auto date : {Date::june6, Date::july1, Date::july26}) {
        Spectrum image(date);

        struct Probe {
            int x, y;
            float nir;
        };

        std::vector<Probe> shore;
        std::vector<int> pure;
        for (int y = 25; y < N - 25; y += 10) {
            for (int x = 25; x < N - 25; x += 10) {
                auto band = image.at(x, y);
                float near = wet(x, y, 20);
                if (near > .999f) {
                    pure.push_back(band.nir);
                }
                if (near < .1f || near > .9f) {
                    continue;
                }
                float nir = band.nir;
                shore.push_back({x, y, nir});
            }
        }
        if (pure.empty() || shore.empty()) {
            throw std::runtime_error("No lake samples");
        }
        std::sort(pure.begin(), pure.end());
        printf("Date %d, %zu shore sites, water B08 DN %d/%d/%d\n", int(date), shore.size(),
               pure[pure.size() / 10], pure[pure.size() / 2], pure[pure.size() * 9 / 10]);
        for (int half : {-1, 0, 1}) {
            for (int r : {5, 8, 10}) {
                float best = -1, before = 0;
                int a = 0, b = 0;
                for (int j = -10; j <= 10; ++j) {
                    for (int i = -10; i <= 10; ++i) {
                        double x = 0, y = 0, xx = 0, xy = 0, yy = 0;
                        int n = 0;
                        for (auto &site : shore) {
                            if (half >= 0 && (site.y >= N / 2) != half) {
                                continue;
                            }
                            float h = wet(site.x + i, site.y + j, r);
                            float v = source::clamp((site.nir - pure[pure.size() / 2]) / 2600.f);
                            x += h;
                            y += v;
                            xx += h * h;
                            xy += h * v;
                            yy += v * v;
                            n++;
                        }
                        double corr =
                            (x * y - n * xy) / std::sqrt((n * xx - x * x) * (n * yy - y * y));
                        if (i == 0 && j == 0) {
                            before = float(corr);
                        }
                        if (corr > best) {
                            a = i;
                            b = j;
                            best = float(corr);
                        }
                    }
                }
                printf("half %d kernel %dm: best DTM offset %+d %+d, corr %.4f vs %.4f\n", half,
                       2 * r, a, b, best, before);
            }
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
