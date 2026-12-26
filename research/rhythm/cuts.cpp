// Luma stream from FFmpeg. Numerical summaries only.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
constexpr int W = 1024, H = 576, N = W * H;
static std::uint8_t luma[2][N];

int main() {
    std::printf("frame,mean,sad,changed,halves\n");
    for (int f = 0;; ++f) {
        auto *current = luma[f & 1], *prior = luma[1 - (f & 1)];
        const size_t count = std::fread(current, 1, N, stdin);
        if (!count) {
            return std::ferror(stdin) ? 1 : 0;
        }
        if (count != N) {
            return 1;
        }
        int mean = 0, changed = 0, sad = 0, halves = 0, pixels = 0;
        for (int y = 3; y < H; y += 7) {
            for (int x = 3; x < W; x += 7) {
                const int i = y * W + x;
                const int d = std::abs(int(current[i]) - int(prior[i]));
                mean += current[i];
                sad += d;
                changed += d > 3;
                halves += d > 32;
                ++pixels;
            }
        }
        const double inv = 1.0 / pixels;
        std::printf("%d,%.4f,%.4f,%.5f,%.5f\n", f, mean * inv, sad * inv, changed * inv,
                    halves * inv);
    }
}
