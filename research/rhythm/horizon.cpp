// Track vertical sky/terrain edge motion in narrow background strips.
// The near cockpit and the moving runway are outside these rectangles.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr int W = 1024, H = 576, N = W * H;
static std::uint8_t frame[N];

struct Strip {
    double y;
    double coverage;
    double deviation;
};

Strip horizon(int x0, int y0, int y1) {
    constexpr int width = 80;
    std::array<double, width> h{};
    int n = 0;
    for (int x = x0; x < x0 + width; ++x) {
        int best = 72, edge = 0;
        for (int y = y0; y < y1; ++y) {
            const auto *p = frame + y * W + x;
            const int c = p[-W] + p[-2 * W] + p[-3 * W] - p[W] - p[2 * W] - p[3 * W];
            if (c > best) {
                best = c;
                edge = y;
            }
        }
        if (!edge) {
            continue;
        }
        double total = 0, moment = 0;
        for (int y = edge - 3; y <= edge + 3; ++y) {
            const auto *p = frame + y * W + x;
            double m = std::max(0, int(p[-W]) - p[W]);
            total += m;
            moment += m * y;
        }
        h[n++] = moment / std::max(1., total);
    }
    if (!n) {
        return {};
    }
    std::nth_element(h.begin(), h.begin() + n / 2, h.begin() + n);
    const double median = h[n / 2];
    double y = 0, d = 0;
    int hits = 0;
    for (int i = 0; i < n; ++i) {
        if (std::abs(h[i] - median) < 9) {
            ++hits;
            y += h[i];
            d += h[i] * h[i];
        }
    }
    y /= hits;
    return {y, double(hits) / width, std::sqrt(std::max(0., d / hits - y * y))};
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        return 2;
    }
    int start = std::atoi(argv[1]);
    bool front = start > 3990;
    std::printf("frame,y1,c1,s1,y2,c2,s2,y3,c3,s3,mean\n");
    for (int f = start;; ++f) {
        auto size = std::fread(frame, 1, N, stdin);
        if (!size) {
            return std::ferror(stdin) ? 1 : 0;
        }
        if (size != N) {
            return 1;
        }
        std::printf("%d", f);
        for (int x : {104, 232, front ? 784 : 932}) {
            auto a = horizon(x, front ? 310 : 238, front ? 450 : 360);
            std::printf(",%.5f,%.4f,%.4f", a.y, a.coverage, a.deviation);
        }
        int total = 0, samples = 0;
        for (int y = 3; y < H; y += 7) {
            for (int x = 3; x < W; x += 7) {
                total += frame[y * W + x];
                ++samples;
            }
        }
        std::printf(",%.4f\n", double(total) / samples);
    }
}
