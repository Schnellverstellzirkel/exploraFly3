#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace fly {
struct FilmOptions {
    unsigned threads = 2; // FFmpeg video codec workers. Child inherits process affinity.
    bool nvenc = false;   // Optional NVIDIA H.264. The default MP4 uses libx264.
    bool nv12 = false;    // For MP4 only, accept packed FilmNV12 readback instead of RGBA.
    std::string credit = "Norwegian terrain adapted from © Kartverket, "
                         "https://www.kartverket.no/ (CC BY 4.0, "
                         "https://creativecommons.org/licenses/by/4.0/)";
};

// Linux offline export. A .mp4 is for playback, a .mkv preserves RGBA8 + float PCM.
// Fill pcm() with interleaved stereo from Sound, then pass the matching fenced,
// tightly packed RGBA8 or FilmNV12 readback to frame(). The pointer is borrowed.
// Call finish() to check FFmpeg and atomically replace the output on success.
// Dropping an unfinished Film discards the temporary file.
class Film {
    struct Encoder;
    std::unique_ptr<Encoder> encoder;

  public:
    static constexpr unsigned rate = 48000;
    Film(std::string path, unsigned width, unsigned height, unsigned fps = 60, unsigned divisor = 1,
         FilmOptions options = {});
    ~Film();

    // For frame i, round both ends of [i, i+1) * divisor/fps to nearest stereo sample.
    std::span<float> pcm();
    void frame(const void *pixels);
    void finish();

    // Optional single-clip loop. Frame 0 is t=0. The video callback returns a
    // stable pixel pointer and the audio callback fills a corresponding PCM span.
    template <class Video, class Audio> void capture(uint32_t count, Video &&video, Audio &&audio) {
        for (uint32_t i = 0; i < count; ++i) {
            const void *pixels = video(i);
            audio(i, pcm());
            frame(pixels);
        }
        finish();
    }
};
} // namespace fly
