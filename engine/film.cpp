#include "film.hpp"
#include <algorithm>
#include <bit>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>
#include <fcntl.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fly {
namespace {
static_assert(std::endian::native == std::endian::little && sizeof(float) == 4 &&
              std::numeric_limits<float>::is_iec559);

constexpr uint32_t tag(const char (&s)[5]) {
    return uint32_t(s[0]) | uint32_t(s[1]) << 8 | uint32_t(s[2]) << 16 | uint32_t(s[3]) << 24;
}

[[noreturn]] void fail(const char *operation, int error = errno) {
    throw std::system_error(error, std::generic_category(), operation);
}

// A single unseekable AVI stream keeps audio and video in order even during
// FFmpeg probing. No second pipe can block the producer and no raw files touch disk.
// FFmpeg interprets zero RIFF and movi sizes from a pipe as open until EOF.
void sendAll(int socket, std::span<iovec> chunks) {
    while (!chunks.empty()) {
        msghdr packet{};
        packet.msg_iov = chunks.data();
        packet.msg_iovlen = chunks.size();
        ssize_t bytes = sendmsg(socket, &packet, MSG_NOSIGNAL);
        if (bytes < 0 && errno == EINTR) {
            continue;
        }
        if (bytes <= 0) {
            fail("Sending frames to FFmpeg", bytes ? errno : EPIPE);
        }
        auto sent = size_t(bytes);
        while (sent >= chunks.front().iov_len) {
            sent -= chunks.front().iov_len;
            chunks = chunks.subspan(1);
            if (chunks.empty()) {
                return;
            }
        }
        chunks.front().iov_base = static_cast<char *>(chunks.front().iov_base) + sent;
        chunks.front().iov_len -= sent;
    }
}

void sendHeader(int socket, unsigned w, unsigned h, unsigned fps, unsigned divisor,
                unsigned frameBytes, bool nv12) {
    constexpr unsigned rate = Film::rate, stereo = 2 * sizeof(float);
    const unsigned format = nv12 ? tag("NV12") : tag("RGBA"), bits = nv12 ? 12 : 32;
    const unsigned microseconds = unsigned((1000000ull * divisor + fps / 2) / fps);
    // Each strl contains AVISTREAMHEADER and BITMAPINFOHEADER or WAVEFORMAT.
    // The RGBA FourCC selects a top-down packed image in libavformat.
    // clang-format off
    uint32_t header[]{
        tag("RIFF"), 0, tag("AVI "),
        tag("LIST"), 292, tag("hdrl"),
        tag("avih"), 56, microseconds, 0, 0, 0x100, 0, 0, 2, frameBytes, w, h, 0, 0, 0, 0,
        tag("LIST"), 116, tag("strl"),
        tag("strh"), 56, tag("vids"), format, 0, 0, 0, divisor, fps, 0, 0, frameBytes,
            UINT32_MAX, 0, 0, w | (h << 16),
        tag("strf"), 40, 40, w, h, 1 | (bits << 16), format, frameBytes, 0, 0, 0, 0,
        tag("LIST"), 92, tag("strl"),
        tag("strh"), 56, tag("auds"), 0, 0, 0, 0, 1, rate, 0, 0, 0, UINT32_MAX, stereo, 0, 0,
        tag("strf"), 16, 3 | (2 << 16), rate, stereo * rate, stereo | (32 << 16),
        tag("LIST"), 0, tag("movi")};
    // clang-format on
    static_assert(sizeof header == 324);
    iovec data[]{{header, sizeof header}};
    sendAll(socket, data);
}

std::vector<std::string> command(const std::string &output, bool lossless, unsigned fps,
                                 unsigned divisor, const FilmOptions &opts) {
    using std::to_string;
    std::vector<std::string> args{"ffmpeg", "-nostdin", "-loglevel", "error", "-xerror", "-y"};
    args.insert(args.end(), {"-threads", "1", "-filter_threads", "1", "-f", "avi", "-probesize",
                             "32", "-analyzeduration", "1", "-i", "pipe:0"});
    args.insert(args.end(), {"-map", "0:v:0", "-map", "0:a:0", "-fps_mode", "passthrough",
                             "-threads:v", to_string(opts.threads), "-threads:a", "1"});
    args.insert(args.end(), {"-color_primaries", "bt709", "-color_trc", "iec61966-2-1", "-metadata",
                             "comment=" + opts.credit});
    if (lossless) {
        args.insert(args.end(), {"-c:v", "ffv1", "-level", "3", "-slicecrc", "1", "-g", "1",
                                 "-pix_fmt", "bgra", "-colorspace", "rgb", "-color_range", "pc",
                                 "-c:a", "pcm_f32le", "-f", "matroska"});
    } else {
        // Preserve the display's sRGB transfer. Specify the RGB -> Y'CbCr
        // coefficients, chroma siting, range and file tags even for small frames.
        args.insert(
            args.end(),
            {"-vf",
             opts.nv12
                 ? "format=nv12"
                 : "scale=out_color_matrix=bt709:in_range=pc:out_range=tv:out_h_chr_pos=0:"
                   "out_v_chr_pos=128:flags=bicubic+accurate_rnd+full_chroma_inp,format=yuv420p",
             "-colorspace", "bt709", "-color_range", "tv", "-chroma_sample_location", "left", "-g",
             to_string((2 * fps + divisor / 2) / divisor), "-profile:v", "high"});
        if (opts.nvenc) {
            args.insert(args.end(), {"-c:v",          "h264_nvenc", "-preset",     "p6",
                                     "-tune",         "hq",         "-rc",         "vbr",
                                     "-b:v",          "0",          "-cq",         "26",
                                     "-bf",           "3",          "-b_ref_mode", "middle",
                                     "-rc-lookahead", "16",         "-spatial-aq", "1",
                                     "-temporal-aq",  "1"});
        } else {
            args.insert(args.end(), {"-c:v", "libx264", "-preset", "veryfast", "-crf", "17"});
        }
        args.insert(args.end(),
                    {"-c:a", "aac", "-b:a", "192k", "-use_editlist", "1", "-movie_timescale",
                     to_string(Film::rate), "-video_track_timescale", to_string(fps), "-movflags",
                     "+faststart", "-f", "mp4"});
    }
    args.push_back("file:" + output);
    return args;
}
} // namespace

struct Film::Encoder {
    std::string destination, temporary;
    int socket = -1;
    pid_t pid = -1;
    unsigned bytes{}, fps{};
    uint64_t step{}, phase{};
    std::vector<float> samples;
    bool started{}, ready{};

    void start(unsigned w, unsigned h, unsigned divisor, const FilmOptions &opts) {
        const bool lossless = destination.ends_with(".mkv");
        if ((!lossless && !destination.ends_with(".mp4")) ||
            destination.find('\0') != std::string::npos ||
            opts.credit.find('\0') != std::string::npos) {
            throw std::invalid_argument("Film requires a local .mp4 or .mkv output");
        }
        if (w < 32 || h < 18 || w > 8192 || h > 8192 || (!lossless && (w % 2 || h % 2))) {
            throw std::invalid_argument("Invalid film dimensions (MP4 requires even sides)");
        }
        if (opts.nv12 && (lossless || w % 4)) {
            throw std::invalid_argument("NV12 film requires MP4 and a width divisible by four");
        }
        if (!divisor || fps < divisor || fps > 240ull * divisor || fps > 1000000 || !opts.threads ||
            opts.threads > 64) {
            throw std::invalid_argument("Invalid film rate or codec thread count");
        }
        bytes = opts.nv12 ? 3 * w * h / 2 : 4 * w * h;
        phase = fps / 2;
        step = uint64_t(rate) * divisor;
        samples.resize(2 * ((step + fps - 1) / fps));

        auto path = std::filesystem::absolute(destination);
        destination = path.string();
        std::string staging = (path.parent_path() / ".explorafly-XXXXXX").string();
        int file = mkostemp(staging.data(), O_CLOEXEC);
        if (file < 0) {
            fail("Creating temporary film");
        }
        close(file);
        temporary.swap(staging);
        auto args = command(temporary, lossless, fps, divisor, opts);
        std::vector<char *> argv;
        for (auto &arg : args) {
            argv.push_back(arg.data());
        }
        argv.push_back(nullptr);

        int pair[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) {
            fail("Creating FFmpeg socket");
        }
        socket = pair[0];
        posix_spawn_file_actions_t actions;
        int error = posix_spawn_file_actions_init(&actions);
        if (!error) {
            error = posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO);
            if (!error) {
                error = posix_spawn_file_actions_addclosefrom_np(&actions, 3);
            }
            if (!error) {
                error = posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
            }
            posix_spawn_file_actions_destroy(&actions);
        }
        close(pair[1]);
        if (error) {
            pid = -1;
            fail("Starting FFmpeg", error);
        }
        sendHeader(socket, w, h, fps, divisor, bytes, opts.nv12);
    }

    int stop() noexcept {
        if (socket >= 0) {
            close(std::exchange(socket, -1));
        }
        if (pid < 0) {
            return -1;
        }
        int status = 0;
        pid_t child = std::exchange(pid, -1);
        while (waitpid(child, &status, 0) == -1) {
            if (errno != EINTR) {
                return -1;
            }
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

    ~Encoder() {
        stop();
        if (!temporary.empty()) {
            unlink(temporary.c_str());
        }
    }

    std::span<float> block() {
        if (socket < 0) {
            throw std::logic_error("Film is closed");
        }
        return {samples.data(), 2 * size_t((phase + step) / fps)};
    }
};

Film::Film(std::string path, unsigned width, unsigned height, unsigned fps, unsigned divisor,
           FilmOptions options)
    : encoder(std::make_unique<Encoder>()) {
    encoder->destination = std::move(path);
    auto common = std::max(1u, std::gcd(fps, divisor));
    encoder->fps = fps / common;
    encoder->start(width, height, divisor / common, options);
}

Film::~Film() = default;

std::span<float> Film::pcm() {
    auto audio = encoder->block();
    if (!encoder->ready) {
        // A short write by a callback must not replay samples from the previous frame.
        std::fill(audio.begin(), audio.end(), std::numeric_limits<float>::quiet_NaN());
        encoder->ready = true;
    }
    return audio;
}

void Film::frame(const void *pixels) {
    auto &e = *encoder;
    auto audio = e.block();
    if (!pixels || !e.ready) {
        throw std::invalid_argument("Missing film readback or PCM block");
    }
    for (float sample : audio) {
        if (!std::isfinite(sample)) {
            throw std::invalid_argument("Incomplete or non-finite film audio");
        }
    }
    uint32_t videoHeader[]{tag("00db"), e.bytes},
        audioHeader[]{tag("01wb"), uint32_t(audio.size_bytes())};
    iovec data[]{{videoHeader, sizeof videoHeader},
                 {const_cast<void *>(pixels), e.bytes},
                 {audioHeader, sizeof audioHeader},
                 {audio.data(), audio.size_bytes()}};
    try {
        sendAll(e.socket, data);
    } catch (...) {
        e.stop();
        throw;
    }
    e.phase = (e.phase + e.step) % e.fps;
    e.ready = false;
    e.started = true;
}

void Film::finish() {
    auto &e = *encoder;
    if (!e.started || e.ready || e.socket < 0) {
        throw std::logic_error("Film is empty, incomplete or closed");
    }
    if (int status = e.stop()) {
        throw std::runtime_error("FFmpeg export failed with status " + std::to_string(status));
    }
    if (rename(e.temporary.c_str(), e.destination.c_str()) != 0) {
        fail("Finalizing local film");
    }
    e.temporary.clear();
}
} // namespace fly
