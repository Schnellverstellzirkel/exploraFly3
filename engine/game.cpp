#include "version.hpp"
#include "audio.hpp"
#include "devices.hpp"
#include "flightdeck.hpp"
#include "host.hpp"
#include "journey.hpp"
#include "png.hpp"
#include "resident_resize.hpp"
#include "telemetry.hpp"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace fly {
namespace {
using Clock = std::chrono::steady_clock;
using Speed = Timeline::Speed;
using namespace std::string_view_literals;

void usage() {
    puts("ExploraFly3 " EXPLORAFLY_VERSION " · Free flight in the Westland Wyvern S.4\n"
         "./fly [--route 1] [--mount chase] [--size 1440x810] [--single] [--ev 0]\n"
         "      [--fullscreen] [--vsync] [--mute] [--hud] [--stats] [--controls] [--glasses] [--hints | "
         "--no-hints]\n"
         "      [--record flight.eft | --replay flight.eft] [--frames n]\n"
         "./fly --capture photo.png [--start seconds] [options]\n"
         "./fly --film video.mp4|master.mkv [--seconds 6] [--fps 60] [--nvenc] [--start seconds]\n"
         "Cameras   cockpit  fin  port  starboard  chase  orbit\n"
         "Locations");
    int i = 0;
    for (const auto &r : itinerary::routes) {
        printf("   %d  %.*s\n", ++i, int(r.name.size()), r.name.data());
    }
    puts("F1 shows the flight controls. Esc closes the game.");
}

template <class T> T number(std::string_view s, T low, T high) {
    T n{};
    auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (error != std::errc{} || end != s.data() + s.size() || !(n >= low && n <= high)) {
        throw std::invalid_argument("Out of range or invalid number " + std::string(s));
    }
    return n;
}

Settings arguments(int argc, char **argv) {
    Settings s;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        auto next = [&]() -> std::string_view {
            if (++i >= argc || !*argv[i]) {
                throw std::invalid_argument("Missing value for " + std::string(arg));
            }
            return argv[i];
        };
        if (arg == "--version") {
            puts("ExploraFly3 " EXPLORAFLY_VERSION);
            std::exit(0);
        }
        if (arg == "--help" || arg == "-h") {
            usage();
            std::exit(0);
        } else if (arg == "--route") {
            s.route = number<unsigned>(next(), 1, itinerary::routes.size()) - 1;
        } else if (arg == "--mount") {
            auto name = next();
            auto pos = std::find(mounts.begin(), mounts.end(), name);
            if (pos == mounts.end()) {
                throw std::invalid_argument("Unknown camera " + std::string(name));
            }
            s.mount = uint32_t(pos - mounts.begin());
        } else if (arg == "--size") {
            auto size = next();
            auto x = size.find('x');
            if (x == size.npos) {
                throw std::invalid_argument("Expected --size WIDTHxHEIGHT");
            }
            s.size = {number<unsigned>(size.substr(0, x), 128, 8192),
                      number<unsigned>(size.substr(x + 1), 72, 8192)};
        } else if (arg == "--single") {
            s.single = true;
        } else if (arg == "--fullscreen") {
            s.fullscreen = true;
        } else if (arg == "--vsync") {
            s.sync = true;
        } else if (arg == "--mute") {
            s.mute = true;
        } else if (arg == "--stats") {
            s.profile = true;
        } else if (arg == "--glasses") {
            s.glasses = true;
        } else if (arg == "--hints" || arg == "--no-hints") {
            s.hints = arg == "--hints";
            s.hideHints = !s.hints;
        } else if (arg == "--hud") {
            s.instruments = true;
        } else if (arg == "--controls") {
            s.help = true;
        } else if (arg == "--nvenc") {
            s.nvenc = true;
        } else if (arg == "--frames") {
            s.frames = number<unsigned>(next(), 1, 100000000);
        } else if (arg == "--capture") {
            s.capture = next();
        } else if (arg == "--record") {
            s.record = next();
        } else if (arg == "--replay") {
            s.replay = next();
        } else if (arg == "--film") {
            s.film = next();
        } else if (arg == "--seconds") {
            s.seconds = number<double>(next(), .001, 3600.);
        } else if (arg == "--start") {
            s.start = number<double>(next(), 0, 3600.);
        } else if (arg == "--fps") {
            s.rate = number<unsigned>(next(), 1, 240);
        } else if (arg == "--ev") {
            s.compensation = number<double>(next(), -5., 5.);
        } else {
            throw std::invalid_argument("Unknown option " + std::string(arg));
        }
    }
    if (!s.capture.empty() && !s.film.empty()) {
        throw std::invalid_argument("Select either a still or a film");
    }
    if (!s.replay.empty() && !s.record.empty()) {
        throw std::invalid_argument("Select recording or playback");
    }
    if (!s.record.empty() && (s.record == s.capture || s.record == s.film)) {
        throw std::invalid_argument("Use distinct output files");
    }
    if (!s.replay.empty() && (s.replay == s.capture || s.replay == s.film)) {
        throw std::invalid_argument("Keep replay and output paths separate");
    }
    if (Timeline::hz % s.rate) {
        throw std::invalid_argument("Film FPS must divide 240");
    }
    return s;
}

std::string fileName(const char *type) {
    std::filesystem::create_directories("work/runs");
    auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch());
    return "work/runs/wyvern-" + std::to_string(stamp.count()) + type;
}

void flyLive(Settings settings) {
    auto start = Clock::now();
    Terrain field;
    loadWorld(field, settings);
    Host host;
    host.open("ExploraFly3 " EXPLORAFLY_VERSION "    /    Westland Wyvern S.4",
              int(settings.size.width), int(settings.size.height), settings.fullscreen,
              settings.sync, true);
    if (host.extent.width && host.extent.height) {
        settings.size = host.extent;
    }
    Journey trip(field, settings);
    Devices devices(host.window);
    Renderer renderer;
    renderer.create(host.gpu, field, settings.size);
    trip.surface.lakes = &renderer.contactLakes;
    Flightdeck deck;
    deck.create(host.gpu, renderer.final);
    Audio audio;
    bool enabled = !settings.mute && audio.open();
    if (!settings.mute && !enabled) {
        fprintf(stderr, "Audio unavailable. %s\n", SDL_GetError());
    }
    Telemetry stats;
    Timeline timeline;
    HostDrain drain{host};
    std::string last = settings.record;
    auto stopRecording = [&] {
        if (trip.recording) {
            trip.save(last.c_str());
        }
    };
    unsigned submitted = 0;
    bool paused = false;
    Speed speed = Speed::normal;
    auto lastTick = Clock::now();
    printf("Ready in %.2f s · %ux%u · %.*s · F1 controls · F2 timings · Esc quit\n",
           std::chrono::duration<double>(lastTick - start).count(), settings.size.width,
           settings.size.height, int(trip.location().size()), trip.location().data());
    fflush(stdout);
    bool quit = false;
    bool azerty = SDL_GetKeyFromScancode(SDL_SCANCODE_A) == SDLK_q;
    auto events = [&] {
        devices.liveView(!trip.player);
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_KEYMAPCHANGED) {
                azerty = SDL_GetKeyFromScancode(SDL_SCANCODE_A) == SDLK_q;
            }
            host.handle(event);
            devices.handle(event);
            quit |= event.type == SDL_QUIT ||
                    (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE &&
                     event.window.windowID == SDL_GetWindowID(host.window));
        }
    };
    while (!quit && (!settings.frames || submitted < settings.frames)) {
        events();
        if (quit) {
            break;
        }
        if (host.minimized()) {
            if (enabled) {
                trip.sound.volume = 0.;
                audio.update(trip.sound);
            }
            SDL_WaitEventTimeout(nullptr, 60);
            lastTick = Clock::now();
            continue;
        }
        auto f = host.acquire();
        if (!f) {
            continue;
        }
        // Acquire can wait for the display. Consume newer input just before
        // evaluating this frame. Host destruction accepts an unused slot.
        events();
        auto now = Clock::now();
        auto dt = std::chrono::duration_cast<std::chrono::nanoseconds>(now - lastTick).count();
        lastTick = now;
        if (submitted && dt > 0) {
            stats.push(dt * 1.e-6, &f->report);
        }
        auto action = devices.frame(dt * 1.e-9, host.focused());
        if (quit || action.quit) {
            break;
        }
        if (action.fullscreen) {
            host.setFullscreen(!host.fullscreen());
        }
        if (action.vsync) {
            host.setVsync(!host.vsync());
        }
        settings.help ^= action.help;
        settings.hideHints ^= action.hints;
        if (action.glasses) {
            trip.toggleGlasses();
        }
        settings.profile ^= action.performance;
        settings.instruments ^= action.telemetry;
        if (action.pause) {
            paused = !paused;
        }
        if (action.slower) {
            speed = Speed(std::max(1, int(speed) / 2));
        }
        if (action.faster) {
            speed = Speed(std::min(8, int(speed) * 2));
        }
        if (action.record) {
            if (trip.recording) {
                stopRecording();
            } else {
                last = fileName(".eft");
                trip.beginRecording();
                printf("Recording %s\n", last.c_str());
            }
        }
        if (action.play) {
            stopRecording();
            if (trip.player) {
                trip.leaveReplay();
            } else if (trip.play()) {
                timeline.remainder = 0;
                paused = false;
            } else {
                puts("Record a flight with F6 before playback");
            }
            devices.reset();
        }
        if (action.reset || action.region) {
            if (action.region) {
                trip.nextRoute();
            } else {
                trip.launchAt(trip.route);
            }
            devices.reset();
            timeline.remainder = 0;
            paused = false;
            printf("Air start · %.*s\n", int(trip.location().size()), trip.location().data());
        }
        if (settings.size.width != host.extent.width ||
            settings.size.height != host.extent.height) {
            host.drain();
            resizeRenderer(renderer, host.gpu, host.extent);
            settings.size = host.extent;
            trip.resize(settings.size);
        }
        if (!trip.player) {
            if (action.center || action.camera || action.mount >= 0) {
                // The number keys select filming mounts explicitly. C and
                // gamepad A always return to one of the two flying views.
                unsigned id = trip.rig.mount;
                if (action.mount >= 0) {
                    id = unsigned(action.mount);
                } else if (action.camera) {
                    id = id == 0 ? 4 : 0;
                }
                trip.select(id);
            }
            if (action.forward) {
                trip.recenter();
            }
            trip.look(action.pan, action.tilt, action.zoom);
            if (paused && trip.scene.sensor.glasses &&
                (action.forward || action.pan != 0. || action.tilt != 0.)) {
                trip.snapLook();
            }
        }
        bool frozen = paused || !host.focused() || trip.finished();
        auto simSpeed = frozen ? Speed::paused : speed;
        devices.prepare(timeline, dt, simSpeed);
        auto tick = [&](int64_t) {
            auto resets = trip.resets;
            trip.step(devices.sample());
            if (resets != trip.resets) {
                devices.reset();
            }
        };
        if (paused && action.step) {
            tick(timeline.tick++);
        } else {
            timeline.advance(dt, simSpeed, tick);
        }
        if (trip.full) {
            stopRecording();
        }
        trip.sample(timeline.fraction());
        if (frozen) {
            trip.sound.volume = 0.;
        }
        if (enabled) {
            audio.update(trip.sound);
        }
        if (action.screenshot) {
            f->screen.view = VK_NULL_HANDLE;
        }
        trip.render(*f, renderer);
        std::string_view status = frozen           ? "Paused"
                                  : trip.recording ? "Recording"
                                  : trip.player    ? "Replay"
                                                   : "";
        FlightdeckData overlay{.help = settings.help,
                               .performance = settings.profile,
                               .telemetry = settings.instruments,
                               .aircraft = &trip.shown,
                               .agl = trip.scene.aircraft.clearance,
                               .timing = &stats,
                               .status = status,
                               .hints = !settings.hideHints,
                               .glasses = trip.scene.sensor.glasses,
                               .azerty = azerty};
        if (!action.screenshot && deck.draw(*f, renderer.final, overlay)) {
            f->mark("overlays");
        }
        Buffer png;
        if (action.screenshot) {
            png.create(host.gpu, 4ull * settings.size.width * settings.size.height,
                       VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
            renderer.final.readback(f->cmd, png);
        }
        host.present(renderer.final);
        ++submitted;
        if (action.screenshot) {
            auto file = fileName(".png");
            f->wait();
            savePng(file.c_str(), settings.size, png);
            printf("Saved %s\n", file.c_str());
            lastTick = Clock::now();
        }
        if (!host.focused()) {
            SDL_WaitEventTimeout(nullptr, 30);
        }
    }
    host.drain();
    stopRecording();
    auto report = stats.stats();
    printf("Submitted %u · %lld physics ticks · %.2f s lost · input overruns %llu · stereo samples "
           "%llu\n",
           submitted, (long long)timeline.tick, double(timeline.lost) * 1.e-9,
           (unsigned long long)devices.overruns(), (unsigned long long)audio.rendered());
    if (report.samples) {
        printf("Wall ms median %.3f p99 %.3f max %.3f · GPU mean %.3f ms · %u intervals\n",
               report.p50, report.p99, report.peak, stats.gpu().mean(), report.samples);
    }
}
} // namespace
} // namespace fly

int main(int argc, char **argv) try {
    auto settings = fly::arguments(argc, argv);
    puts("Adapted terrain © Kartverket and Náttúrufræðistofnun CC BY 4.0 · "
         "Contains modified Copernicus Sentinel data 2018 and 2026 "
         "· assets/SOURCES.md");
    if (settings.offline()) {
        fly::exportFlight(settings);
    } else {
        fly::flyLive(settings);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "ExploraFly3 · %s\n", e.what());
    return 1;
}
