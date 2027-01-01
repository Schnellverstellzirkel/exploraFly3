#include "journey.hpp"
#include "approach.hpp"
#include "traveler_sound.hpp"
#include "film.hpp"
#include "filmgpu.hpp"
#include "flightdeck.hpp"
#include "png.hpp"
#include "telemetry.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace fly {
namespace {
struct RecordedFrame {
    FlightdeckData overlay;
    SoundState sound;
};

// Only the frame producer knows about the scene. The capture queue, history
// warm-up, GPU packing, output order and encoder are shared across maps.
template <typename Draw, typename Advance>
void capture(const Settings &settings, const Gpu &gpu, CameraPipeline &renderer, unsigned frames,
             Draw draw, Advance advance) {
    const auto size = settings.size;
    const bool video = !settings.film.empty();
    const bool airfield = settings.map == StartMap::airfield;
    std::optional<Film> film;
    std::optional<Sound> synthesis;
    if (video && !settings.mute) {
        synthesis.emplace(airfield ? Powerplant::traveler : Powerplant::wyvern);
    }
    FilmNV12 packed;
    Buffer image[framesInFlight];
    // Each image carries an interval of physics observations. At 1 fps
    // this is 240 states per slot, at 60 fps it is only four.
    static_assert(Film::rate == Sound::rate && Film::rate % Timeline::hz == 0);
    constexpr unsigned samplesPerTick = Sound::rate / Timeline::hz;
    const unsigned ticks = Timeline::hz / settings.rate;
    std::vector<SoundState> sound(synthesis ? framesInFlight * ticks : 0);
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
        if (airfield) {
            options.credit = "Kerrville Municipal Airport. Elevation from USGS 3DEP, imagery from "
                             "USDA NAIP. See assets/SOURCES.md.";
        } else {
            options.credit +=
                ". Icelandic terrain adapted from © Náttúrufræðistofnun (https://www.natt.is/), "
                "CC BY 4.0. Contains modified Copernicus Sentinel data 2018, 2022 and 2026. See "
                "assets/SOURCES.md.";
        }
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
        draw(f, 0, i == framesInFlight);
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
        if (synthesis) {
            if (audio.size() != 2 * ticks * samplesPerTick) {
                throw std::logic_error("Film and simulation clocks disagree");
            }
            for (unsigned j = 0; j < ticks; ++j) {
                synthesis->render(sound[id * ticks + j], audio.data() + 2 * j * samplesPerTick,
                                  samplesPerTick);
            }
        } else {
            std::fill(audio.begin(), audio.end(), 0.f);
        }
        film->frame(nv12 ? packed.pixels(id) : image[id].ptr);
    };
    for (unsigned i = 0; i < frames; ++i) {
        unsigned slot = i % framesInFlight;
        if (i >= framesInFlight) {
            write(slot);
        }
        auto &f = queue.slots[slot];
        auto state = draw(f, i, false);
        if (synthesis) {
            sound[slot * ticks] = state.sound;
        }
        if (overlay) {
            state.overlay.performance = settings.profile;
            state.overlay.timing = &timing;
            deck.draw(f, renderer.final, state.overlay);
        }
        if (nv12) {
            packed.record(f.cmd, slot);
        } else {
            renderer.final.readback(f.cmd, image[slot]);
        }
        f.mark("readback");
        f.submit();
        if (video) {
            // Draw and label the left endpoint before advancing. Include
            // the tail of the last frame in a recorded trace, but never
            // sample past the right endpoint or move during warm-up.
            for (unsigned j = 1; j < ticks; ++j) {
                auto sample = advance(i * ticks + j, bool(synthesis));
                if (synthesis) {
                    sound[slot * ticks + j] = sample;
                }
            }
            if (i + 1 < frames) {
                advance((i + 1) * ticks, false);
            }
        }
    }
    for (unsigned i = frames - std::min(frames, framesInFlight); i < frames; ++i) {
        write(i % framesInFlight);
    }
    if (film) {
        film->finish();
    }
    auto stats = timing.stats();
    printf("%s · %u frames · %ux%u · GPU including capture median %.4f ms p99 "
           "%.4f ms\n",
           video ? settings.film.c_str() : settings.capture.c_str(), frames, size.width,
           size.height, stats.p50, stats.p99);
    for (const auto &stage : timing.stages()) {
        printf("  %-16s mean %7.4f  peak %7.4f ms\n", stage.name, stage.mean(), stage.peak);
    }
}

void exportAirfield(const Settings &settings) {
    Gpu gpu;
    gpu.open();
    CameraPipeline camera;
    camera.allocateSensor(gpu, settings.size);
    camera.createOptics(gpu);
    Approach approach;
    approach.create(gpu, camera);
    unsigned frames = settings.film.empty()
                          ? 1u
                          : std::max(1u, unsigned(std::lround(settings.seconds * settings.rate)));
    // Derive every time from the 240 Hz tick, including the first
    // sample of each video frame and any wrap inside the frame.
    auto sample = [&](unsigned tick, bool audible) {
        double seconds = settings.start + double(tick) / Timeline::hz;
        double time = std::fmod(seconds, Approach::length);
        auto view = approach.sample(time, settings.compensation);
        SoundState sound;
        if (audible) {
            sound = traveler::listen(view, approach, uint32_t(seconds / Approach::length),
                                     settings.airfieldGlasses);
        }
        struct Instant {
            double time;
            ApproachView view;
            SoundState sound;
        };
        return Instant{time, view, sound};
    };
    capture(
        settings, gpu, camera, frames,
        [&](Frame &f, unsigned i, bool) {
            auto [time, view, sound] = sample(i * (Timeline::hz / settings.rate),
                                              !settings.mute && !settings.film.empty());
            f.begin();
            approach.record(f, camera, view, time, settings.airfieldGlasses);
            return RecordedFrame{{.hints = settings.hints || settings.help || settings.instruments,
                                  .glasses = settings.airfieldGlasses,
                                  .traveler = TravelerMode::approach},
                                 sound};
        },
        [&](unsigned tick, bool audible) {
            return audible ? sample(tick, true).sound : SoundState{};
        });
}

void exportWyvern(const Settings &settings) {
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

    capture(
        settings, gpu, renderer, frames,
        [&](Frame &f, unsigned, bool prime) {
            journey.sample(0.);
            if (prime && !journey.player) {
                renderer.optics.prime();
            }
            journey.render(f, renderer);
            return RecordedFrame{{.help = settings.help,
                                  .telemetry = settings.instruments,
                                  .aircraft = &journey.shown,
                                  .agl = journey.scene.aircraft.clearance,
                                  .hints = settings.hints,
                                  .glasses = journey.scene.sensor.glasses},
                                 journey.sound};
        },
        [&](unsigned, bool audible) {
            journey.step({});
            if (audible) {
                journey.sample(0.);
            }
            return journey.sound;
        });
    if (journey.recording) {
        journey.save(settings.record.c_str());
    }
    printf("Last flight tick %lld\n", (long long)journey.tick);
}
} // namespace

void exportFlight(const Settings &settings) {
    if (settings.map == StartMap::airfield) {
        exportAirfield(settings);
    } else {
        exportWyvern(settings);
    }
}
} // namespace fly
