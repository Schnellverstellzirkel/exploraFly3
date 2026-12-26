#include "journey.hpp"
#include "film.hpp"
#include "filmgpu.hpp"
#include "flightdeck.hpp"
#include "png.hpp"
#include "telemetry.hpp"
#include <cstdio>
#include <stdexcept>

namespace fly {
void exportFlight(const Settings &settings) {
    Terrain field;
    loadWorld(field, settings);
    Journey journey(field, settings);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    const auto size = settings.size;
    renderer.create(gpu, field, size);
    journey.surface.lakes = &renderer.contactLakes;
    const int ticksPerFrame = Timeline::hz / settings.rate;
    int64_t first = std::llround(settings.start * Timeline::hz);
    if (journey.player && first > journey.log->ticks()) {
        throw std::runtime_error("Start lies past the end of the replay");
    }
    if (journey.player) {
        journey.seek(uint32_t(first));
    } else {
        for (int64_t i = 0; i < first; ++i) {
            journey.step({});
        }
    }
    const bool video = !settings.film.empty();
    unsigned frames =
        video ? std::max(1u, unsigned(std::lround(settings.seconds * settings.rate))) : 1;
    if (journey.player) {
        frames = std::min(frames,
                          1u + (journey.log->ticks() - uint32_t(first)) / unsigned(ticksPerFrame));
    }

    std::optional<Film> film;
    Sound synthesis;
    FilmNV12 packed;
    Buffer image[framesInFlight];
    SoundState sound[framesInFlight];
    Flightdeck deck;
    bool overlay = settings.help || settings.instruments || settings.profile || settings.hints;
    if (overlay) {
        deck.create(gpu, renderer.final);
    }
    const bool nv12 =
        video && settings.film.ends_with(".mp4") && size.width % 4 == 0 && size.height % 2 == 0;
    if (nv12) {
        packed.create(gpu, renderer.final);
    } else {
        for (auto &slot : image) {
            slot.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        true);
        }
    }
    if (video) {
        FilmOptions options{.threads = 2, .nvenc = settings.nvenc, .nv12 = nv12};
        options.credit +=
            ". Icelandic terrain adapted from © Náttúrufræðistofnun (https://www.natt.is/), "
            "CC BY 4.0. Contains modified Copernicus Sentinel data 2018 and 2026. See assets/SOURCES.md.";
        film.emplace(settings.film, size.width, size.height, settings.rate, 1, options);
    }
    Telemetry timing;
    Frames queue;
    queue.create(gpu, true);
    // Warm temporal history at the requested pose. A locked replay leaves
    // the recorded meter and shutter unchanged. No world tick elapses.
    for (unsigned i = 0; i < 12; ++i) {
        Frame &f = queue.slots[i % framesInFlight];
        f.wait();
        journey.sample(0.);
        // A still frame has no wall-clock interval for the light meter to settle.
        // Consume its first completed measurement, unless the replay owns it.
        if (i == framesInFlight && !journey.player) {
            renderer.optics.prime();
        }
        journey.render(f, renderer);
        f.submit();
    }
    queue.drain();
    auto write = [&](uint32_t id) {
        auto &f = queue.slots[id];
        f.wait();
        timing.push(f.report.total, &f.report);
        if (!video) {
            savePng(settings.capture.c_str(), size, image[id]);
            return;
        }
        auto audio = film->pcm();
        synthesis.render(sound[id], audio.data(), int(audio.size() / 2));
        film->frame(nv12 ? packed.pixels(id) : image[id].ptr);
    };
    for (unsigned i = 0; i < frames; ++i) {
        unsigned slot = i % framesInFlight;
        if (i >= framesInFlight) {
            write(slot);
        }
        if (i) {
            for (int j = 0; j < ticksPerFrame; ++j) {
                journey.step({});
            }
        }
        auto &f = queue.slots[slot];
        journey.sample(0.);
        sound[slot] = journey.sound;
        if (settings.mute) {
            sound[slot].volume = 0.f;
        }
        journey.render(f, renderer);
        if (overlay) {
            deck.draw(f, renderer.final,
                      {.help = settings.help,
                       .performance = settings.profile,
                       .telemetry = settings.instruments,
                       .aircraft = &journey.shown,
                       .agl = journey.scene.aircraft.clearance,
                       .timing = &timing,
                       .hints = settings.hints,
                       .glasses = journey.scene.sensor.glasses});
        }
        if (nv12) {
            packed.record(f.cmd, slot);
        } else {
            renderer.final.readback(f.cmd, image[slot]);
        }
        f.mark("readback");
        f.submit();
    }
    for (unsigned i = frames - std::min(frames, framesInFlight); i < frames; ++i) {
        write(i % framesInFlight);
    }
    if (film) {
        film->finish();
    }
    if (journey.recording) {
        journey.save(settings.record.c_str());
    }
    auto stats = timing.stats();
    printf("%s · %u frames · %ux%u · last tick %lld · GPU including capture median %.4f ms p99 "
           "%.4f ms\n",
           video ? settings.film.c_str() : settings.capture.c_str(), frames, size.width,
           size.height, (long long)journey.tick, stats.p50, stats.p99);
    for (const auto &stage : timing.stages()) {
        printf("  %-16s mean %7.4f  peak %7.4f ms\n", stage.name, stage.mean(), stage.peak);
    }
}
} // namespace fly
