#include "film.hpp"
#include "sound.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

template <class T> void reject(T operation) {
    try {
        operation();
    } catch (const std::logic_error &) {
        return;
    }
    throw std::runtime_error("Expected a film argument or state error");
}

void generate(std::string path, unsigned width, unsigned height, unsigned n, unsigned d,
              unsigned frames) {
    Film out(path, width, height, n, d, {.threads = 1});
    std::ofstream rgba(path + ".rgba", std::ios::binary);
    std::ofstream expected(path + ".f32", std::ios::binary);
    std::vector<uint8_t> pixels(4 * width * height);
    Sound sound;
    uint64_t total = 0;
    for (unsigned i = 0; i < frames; ++i) {
        // A moving colour ramp and a varying fourth channel expose range,
        // channel ordering, row direction and accidental alpha loss.
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                unsigned k = 4 * (y * width + x);
                pixels[k] = (x + 2 * i) * 255 / (width + 2 * frames);
                pixels[k + 1] = y * 255 / (height - 1);
                pixels[k + 2] = (width - 1 - x) * 255 / (width - 1);
                pixels[k + 3] = uint8_t(29 * x + 17 * y + 37 * i);
            }
        }
        auto audio = out.pcm();
        require(audio.data() == out.pcm().data(), "PCM buffer changed within one frame");
        total += audio.size() / 2;
        require(total == ((i + 1ull) * Sound::rate * d + n / 2) / n, "PCM drift");
        SoundState state{.rpm = 1150.f + i, .power = .6f, .speed = 122.f, .pan = .35f};
        sound.render(state, audio.data(), int(audio.size() / 2));
        rgba.write(reinterpret_cast<char *>(pixels.data()), pixels.size());
        expected.write(reinterpret_cast<char *>(audio.data()), audio.size_bytes());
        out.frame(pixels.data());
    }
    rgba.close();
    expected.close();
    require(rgba && expected, "Failed to write reference samples");
    out.finish();
    reject([&] { out.finish(); });
    reject([&] { out.pcm(); });
    printf("%s · %ux%u · %u frames at %u/%u · %llu stereo samples\n", path.c_str(), width, height,
           frames, n, d, (unsigned long long)total);
}
} // namespace

int main(int argc, char **argv) try {
    static_assert(Sound::rate == Film::rate);
    if (argc != 2) {
        throw std::invalid_argument("filmtest EMPTY_OUTPUT_DIRECTORY");
    }
    std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    if (!std::filesystem::is_empty(dir)) {
        throw std::runtime_error("Tests require an empty output directory");
    }
    auto name = (dir / "export with spaces.mp4").string();
    reject([&] { Film f(name, 383, 216); });
    reject([&] { Film f(name, 384, 215); });
    reject([&] { Film f(name, 384, 216, 0); });
    reject([&] { Film f(name, 384, 216, 60, 0); });
    reject([&] { Film f(name, 384, 216, 1000, 1); });
    reject([&] { Film f(name + ".wav", 384, 216); });
    reject([&] { Film f(name, 384, 216, 60, 1, {.threads = 0}); });
    reject([&] { Film f(name, 382, 216, 60, 1, {.nv12 = true}); });
    reject([&] { Film f(name + ".mkv", 384, 216, 60, 1, {.nv12 = true}); });
    {
        std::ofstream(name) << "original";
        Film f(name, 32, 18);
        uint32_t pixels[32 * 18]{};
        reject([&] { f.finish(); });
        reject([&] { f.frame(pixels); });
        auto p = f.pcm();
        std::fill(p.begin(), p.end() - 1, 0.f);
        reject([&] { f.frame(pixels); });
        p.back() = 0;
        p[0] = NAN;
        reject([&] { f.frame(pixels); });
        p[0] = 0;
        reject([&] { f.frame(nullptr); });
        f.frame(pixels);
        f.pcm();
        reject([&] { f.finish(); });
    }
    std::string before;
    std::ifstream(name) >> before;
    require(before == "original", "Abandoned film replaced its destination");
    generate(name, 384, 216, 60000, 1001, 37);
    generate((dir / "odd.mkv").string(), 383, 215, 30000, 1001, 29);
    generate((dir / "single.mp4").string(), 32, 18, 60, 1, 1);
    generate((dir / "fast.mkv").string(), 32, 18, 240, 1, 240);
    for (const auto &entry : std::filesystem::directory_iterator(dir)) {
        require(!entry.path().filename().string().starts_with(".explorafly-"), "Stale film");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
