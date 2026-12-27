#include "audio.hpp"
#include <SDL2/SDL.h>
#include <algorithm>
#include <cstring>

namespace fly {
struct Audio::Device {
    SoundMailbox box;
    Sound sound;
    SDL_AudioDeviceID id{};
    bool started{};

    explicit Device(Powerplant engine) : sound(engine) {}

    enum : unsigned { running, stopping, stopped };

    std::atomic<unsigned> status{running};
    std::atomic<uint64_t> rendered{};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);

    static void SDLCALL callback(void *user, Uint8 *stream, int bytes) noexcept {
        auto &d = *static_cast<Device *>(user);
        unsigned state = d.status.load(std::memory_order_relaxed);
        if (state == stopped) {
            std::memset(stream, 0, bytes);
            return;
        }
        auto *output = reinterpret_cast<float *>(stream);
        int frames = bytes / int(2 * sizeof(float));
        d.sound.render(d.box.latest(), output, frames);
        if (state == stopping) {
            // Complete the shutdown ramp in one block, even on a short buffer.
            int length = std::min(frames, 384);
            float step = 1.f / std::max(length, 1);
            for (int i = 0; i < length; ++i) {
                float gain = (length - 1 - i) * step;
                output[2 * i] *= gain;
                output[2 * i + 1] *= gain;
            }
            std::fill(output + 2 * length, output + 2 * frames, 0.f);
            d.status.store(stopped, std::memory_order_relaxed);
        }
        d.rendered.store(d.rendered.load(std::memory_order_relaxed) + frames,
                         std::memory_order_relaxed);
    }

    ~Device() {
        if (id) {
            if (started) {
                status.store(stopping, std::memory_order_relaxed);
                // Only the game thread waits, with a bound for disconnected devices.
                for (int i = 0; i < 30 && status.load(std::memory_order_relaxed) != stopped; ++i) {
                    SDL_Delay(1);
                }
            }
            SDL_CloseAudioDevice(id);
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
    }
};

Audio::Audio() = default;
Audio::~Audio() = default;

bool Audio::open(Powerplant engine) {
    if (device) {
        return true;
    }
    auto d = std::make_unique<Device>(engine);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        return false;
    }
    SDL_AudioSpec format{};
    format.freq = Sound::rate;
    format.format = AUDIO_F32SYS;
    format.channels = 2;
    format.samples = 256;
    format.callback = Device::callback;
    format.userdata = d.get();
    // Keep the callback format fixed. SDL may convert to the hardware format.
    d->id = SDL_OpenAudioDevice(nullptr, 0, &format, nullptr, 0);
    if (!d->id) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    device = std::move(d);
    return true;
}

void Audio::update(const SoundState &observation) noexcept {
    if (device) {
        device->box.publish(observation);
        if (!device->started) {
            device->started = true;
            SDL_PauseAudioDevice(device->id, 0);
        }
    }
}

uint64_t Audio::rendered() const noexcept {
    return device ? device->rendered.load(std::memory_order_relaxed) : 0;
}
} // namespace fly
