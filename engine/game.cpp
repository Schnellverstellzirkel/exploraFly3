#include "version.hpp"
#include "approach.hpp"
#include "audio.hpp"
#include "traveler_sound.hpp"
#include "traveler_run.hpp"
#include "devices.hpp"
#include "flightdeck.hpp"
#include "host.hpp"
#include "journey.hpp"
#include "look_offset.hpp"
#include "png.hpp"
#include "resident_resize.hpp"
#include "rotation.hpp"
#include "telemetry.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace fly {
namespace {
using Clock = std::chrono::steady_clock;
using Speed = Timeline::Speed;
using namespace std::string_view_literals;

void usage() {
    puts("ExploraFly3 " EXPLORAFLY_VERSION
         " · Free flight in the Westland Wyvern S.4 & Kerrville KERV Rwy 12\n"
         "./fly [--menu | --fjords | --airfield] [--route 1] [--mount chase] [--size 1440x810]\n"
         "      [--single] [--ev 0] [--fullscreen] [--vsync] [--mute] [--hud] [--stats]\n"
         "      [--controls] [--glasses | --no-glasses] [--hints | --no-hints]\n"
         "      [--record flight.eft | --replay flight.eft] [--frames n]\n"
         "./fly --capture photo.png [--start seconds] [options]\n"
         "./fly --film video.mp4|master.mkv [--seconds 6] [--fps 60] [--nvenc] [--start seconds]\n"
         "--airfield also supports --capture and --film. T takes control during the 31-second "
         "loop.\n"
         "Cameras   cockpit  fin  port  starboard  chase  orbit\n"
         "Locations");
    int i = 0;
    for (const auto &r : itinerary::routes) {
        printf("   %d  %.*s\n", ++i, int(r.name.size()), r.name.data());
    }
    puts("M opens the map menu. F1 shows the flight controls. Esc closes the game.");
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
        } else if (arg == "--menu") {
            s.map = StartMap::menu;
        } else if (arg == "--fjords") {
            s.map = StartMap::fjords;
        } else if (arg == "--airfield") {
            s.map = StartMap::airfield;
        } else if (arg == "--route") {
            s.route = number<unsigned>(next(), 1, itinerary::routes.size()) - 1;
            s.map = StartMap::fjords;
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
        } else if (arg == "--glasses" || arg == "--no-glasses") {
            s.airfieldGlasses = s.glasses = arg == "--glasses";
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
    if (s.map == StartMap::airfield && (!s.replay.empty() || !s.record.empty())) {
        throw std::invalid_argument(
            "Flight traces require the Wyvern. Use --film to save the Kerrville approach");
    }
    if (s.offline() || !s.replay.empty() || !s.record.empty() || s.frames) {
        if (s.map == StartMap::menu) {
            s.map = StartMap::fjords;
        }
    }
    return s;
}

std::string fileName(const char *type) {
    std::filesystem::create_directories("work/runs");
    auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch());
    return "work/runs/wyvern-" + std::to_string(stamp.count()) + type;
}

std::string airfieldFileName(const char *type) {
    std::filesystem::create_directories("work/runs");
    auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch());
    return "work/runs/kerrville-" + std::to_string(stamp.count()) + type;
}

bool isWindowClose(const SDL_Event &event, SDL_Window *window) {
    return event.type == SDL_QUIT ||
           (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE &&
            event.window.windowID == SDL_GetWindowID(window));
}

StartMap showMenu(Host &host, Flightdeck &deck, Settings &settings, int &selection) {
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    SDL_SetWindowTitle(host.window, "ExploraFly3 " EXPLORAFLY_VERSION "    /    Select Map");
    std::optional<Image> canvas;
    VkExtent2D canvasSize{};
    auto ensureCanvas = [&](VkExtent2D extent) {
        if (canvas && canvasSize.width == extent.width && canvasSize.height == extent.height) {
            return;
        }
        host.drain();
        canvas.reset();
        canvas.emplace();
        canvas->create(host.gpu, extent, VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        canvasSize = extent;
    };
    auto drawMenuFrame = [&](std::string_view statusText) -> bool {
        auto f = host.acquire(false);
        if (!f) {
            return false;
        }
        ensureCanvas(host.extent);
        f->begin();
        Use clearDst{VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT};
        canvas->transition(f->cmd, clearDst);
        VkClearColorValue bg{{0.025f, 0.039f, 0.056f, 1.0f}};
        vkCmdClearColorImage(f->cmd, canvas->handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bg, 1,
                             &canvas->range);
        canvas->transition(f->cmd, storeOnly);
        FlightdeckData overlay{.menuSelection = selection, .menuStatus = statusText};
        deck.draw(*f, *canvas, overlay);
        host.present(*canvas);
        return true;
    };
    auto toDrawable = [&](int mx, int my) -> std::pair<int, int> {
        int ww = 1, wh = 1;
        SDL_GetWindowSize(host.window, &ww, &wh);
        int px = int(std::llround(double(mx) * double(host.extent.width) / std::max(1, ww)));
        int py = int(std::llround(double(my) * double(host.extent.height) / std::max(1, wh)));
        return {px, py};
    };
    StartMap chosen = StartMap::menu;
    bool quit = false;
    while (!quit && chosen == StartMap::menu) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            host.handle(event);
            if (isWindowClose(event, host.window)) {
                quit = true;
            } else if (event.type == SDL_MOUSEMOTION) {
                auto [px, py] = toDrawable(event.motion.x, event.motion.y);
                auto cards = Flightdeck::menuCards(host.extent);
                for (int i = 0; i < 2; ++i) {
                    if (cards[i].contains(px, py)) {
                        selection = i;
                    }
                }
            } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                auto [px, py] = toDrawable(event.button.x, event.button.y);
                auto cards = Flightdeck::menuCards(host.extent);
                if (cards[0].contains(px, py)) {
                    selection = 0;
                    chosen = StartMap::fjords;
                } else if (cards[1].contains(px, py)) {
                    selection = 1;
                    chosen = StartMap::airfield;
                }
            } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                auto sc = event.key.keysym.scancode;
                if (sc == SDL_SCANCODE_ESCAPE) {
                    quit = true;
                } else if (sc == SDL_SCANCODE_1 || sc == SDL_SCANCODE_KP_1) {
                    selection = 0;
                    chosen = StartMap::fjords;
                } else if (sc == SDL_SCANCODE_2 || sc == SDL_SCANCODE_KP_2) {
                    selection = 1;
                    chosen = StartMap::airfield;
                } else if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W ||
                           sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S ||
                           sc == SDL_SCANCODE_TAB) {
                    selection ^= 1;
                } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER ||
                           sc == SDL_SCANCODE_SPACE) {
                    chosen = selection == 0 ? StartMap::fjords : StartMap::airfield;
                } else if (sc == SDL_SCANCODE_F11) {
                    host.setFullscreen(!host.fullscreen());
                } else if (sc == SDL_SCANCODE_V) {
                    host.setVsync(!host.vsync());
                }
            } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                auto btn = event.cbutton.button;
                if (btn == SDL_CONTROLLER_BUTTON_DPAD_UP || btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                    selection ^= 1;
                } else if (btn == SDL_CONTROLLER_BUTTON_A) {
                    chosen = selection == 0 ? StartMap::fjords : StartMap::airfield;
                } else if (btn == SDL_CONTROLLER_BUTTON_B) {
                    quit = true;
                }
            }
        }
        if (quit) {
            break;
        }
        if (host.minimized()) {
            SDL_WaitEventTimeout(nullptr, 60);
            continue;
        }
        std::string_view loading = chosen == StartMap::fjords
                                       ? "Loading Fjords & World (Westland Wyvern S.4)..."
                                   : chosen == StartMap::airfield
                                       ? "Loading Kerrville Airfield (KERV Rwy 12)..."
                                       : "";
        drawMenuFrame(loading);
        if (chosen == StartMap::menu) {
            SDL_Delay(12);
        }
    }
    host.drain();
    settings.size = host.extent;
    return quit ? StartMap::menu : chosen;
}

bool runAirfield(Host &host, Flightdeck &deck, Settings &settings) {
    auto start = Clock::now();
    SDL_SetWindowTitle(host.window,
                       "ExploraFly3 " EXPLORAFLY_VERSION "    /    Kerrville KERV Rwy 12 (AA-5 Traveler)");
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    std::optional<CameraPipeline> imager;
    std::optional<Approach> approach;
    auto buildScene = [&](VkExtent2D extent) {
        host.drain();
        approach.reset();
        imager.reset();
        imager.emplace();
        approach.emplace();
        imager->allocateSensor(host.gpu, extent);
        imager->createOptics(host.gpu);
        approach->create(host.gpu, *imager);
        settings.size = extent;
    };
    buildScene(host.extent);
    Audio audio;
    const bool audible = !settings.mute && audio.open(Powerplant::traveler);
    if (!settings.mute && !audible) {
        fprintf(stderr, "Audio unavailable. %s\n", SDL_GetError());
    }
    SoundState sound;
    uint32_t segment = 0;
    Telemetry stats;
    double elapsed = settings.start > 0. ? std::fmod(settings.start, Approach::length) : 0.;
    bool paused = false;
    bool glasses = settings.airfieldGlasses;
    Devices devices(host.window);
    devices.liveView(false); // The approach has its own look, zoom and recording controls.
    std::optional<traveler::Run> live;
    bool firstLive = false;
    bool azerty = SDL_GetKeyFromScancode(SDL_SCANCODE_A) == SDLK_q;
    double rate = 1.;
    bool freeLook = false;
    LookOffset head;
    double zoomScale = 1.;
    unsigned submitted = 0;
    bool quit = false, openMenu = false;
    auto lastTick = Clock::now();
    printf("Kerrville Airfield ready in %.2f s · %ux%u · T take control · F4 glasses · P pause · M "
           "menu · Esc quit\n",
           std::chrono::duration<double>(lastTick - start).count(), settings.size.width,
           settings.size.height);
    fflush(stdout);
    auto setLook = [&](bool on) {
        freeLook = on;
        SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE);
        if (!on) {
            head.centre();
        }
    };
    while (!quit && !openMenu && (!settings.frames || submitted < settings.frames)) {
        bool screenshot = false;
        double previous = elapsed;
        bool restarted = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            host.handle(event);
            devices.handle(event);
            if (event.type == SDL_KEYMAPCHANGED) {
                azerty = SDL_GetKeyFromScancode(SDL_SCANCODE_A) == SDLK_q;
            }
            if (isWindowClose(event, host.window)) {
                quit = true;
            } else if (event.type == SDL_MOUSEMOTION && freeLook) {
                head.push(event.motion.timestamp, event.motion.xrel, event.motion.yrel);
            } else if (event.type == SDL_MOUSEBUTTONDOWN) {
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    setLook(!freeLook);
                } else if (event.button.button == SDL_BUTTON_MIDDLE) {
                    setLook(false);
                    zoomScale = 1.;
                }
            } else if (event.type == SDL_MOUSEWHEEL) {
                if (event.wheel.y != 0) {
                    zoomScale = std::clamp(zoomScale * std::pow(1.18, event.wheel.y), 0.55, 6.0);
                }
            } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                auto sc = event.key.keysym.scancode;
                if (live &&
                    (sc == SDL_SCANCODE_R || (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_5))) {
                    live.reset();
                    firstLive = false;
                    devices.reset();
                    restarted = true;
                    paused = false;
                }
                if (sc == SDL_SCANCODE_T && !live && host.focused()) {
                    live.emplace().take(approach->track, elapsed, traveler::Airfield(*approach));
                    firstLive = true;
                    paused = false;
                } else if (sc == SDL_SCANCODE_F && live) {
                    live->flaps();
                } else if (sc == SDL_SCANCODE_ESCAPE) {
                    quit = true;
                } else if (sc == SDL_SCANCODE_M) {
                    openMenu = true;
                } else if (sc == SDL_SCANCODE_F4) {
                    glasses = !glasses;
                } else if (sc == SDL_SCANCODE_F2) {
                    settings.profile = !settings.profile;
                } else if (sc == SDL_SCANCODE_F5) {
                    screenshot = true;
                } else if (sc == SDL_SCANCODE_F8) {
                    settings.hideHints = !settings.hideHints;
                } else if (sc == SDL_SCANCODE_F11) {
                    host.setFullscreen(!host.fullscreen());
                } else if (sc == SDL_SCANCODE_V) {
                    host.setVsync(!host.vsync());
                } else if ((!live && sc == SDL_SCANCODE_SPACE) || sc == SDL_SCANCODE_P) {
                    paused = !paused;
                } else if (sc == SDL_SCANCODE_R) {
                    elapsed = 0.;
                    paused = false;
                    setLook(false);
                    head.reset();
                    zoomScale = 1.;
                } else if (!live && sc == SDL_SCANCODE_LEFT) {
                    elapsed = std::clamp(elapsed - 1.0, 0., Approach::length - 1. / 30.);
                } else if (!live && sc == SDL_SCANCODE_RIGHT) {
                    elapsed = std::clamp(elapsed + 1.0, 0., Approach::length - 1. / 30.);
                } else if (!live && sc == SDL_SCANCODE_COMMA) {
                    paused = true;
                    elapsed = std::clamp(elapsed - 1. / 30., 0., Approach::length - 1. / 30.);
                } else if (!live && sc == SDL_SCANCODE_PERIOD) {
                    paused = true;
                    elapsed = std::clamp(elapsed + 1. / 30., 0., Approach::length - 1. / 30.);
                } else if (sc == SDL_SCANCODE_LEFTBRACKET || sc == SDL_SCANCODE_MINUS) {
                    rate = std::max(0.25, rate * 0.5);
                } else if (sc == SDL_SCANCODE_RIGHTBRACKET || sc == SDL_SCANCODE_EQUALS) {
                    rate = std::min(4.0, rate * 2.0);
                } else if (sc == SDL_SCANCODE_1) {
                    elapsed = 0.;
                } else if (sc == SDL_SCANCODE_2) {
                    elapsed = 6.;
                } else if (sc == SDL_SCANCODE_3) {
                    elapsed = 13.;
                } else if (sc == SDL_SCANCODE_4) {
                    elapsed = 19.;
                } else if (sc == SDL_SCANCODE_5) {
                    elapsed = 24.;
                }
            }
        }
        if (quit || openMenu) {
            break;
        }
        if (freeLook && !host.focused()) {
            setLook(false);
        }
        if (restarted || previous != elapsed) {
            ++segment;
        }
        if (audible && (paused || !host.focused() || host.minimized()) && sound.volume > 0) {
            sound.volume = 0;
            audio.update(sound);
        }
        if (host.minimized()) {
            SDL_WaitEventTimeout(nullptr, 60);
            lastTick = Clock::now();
            continue;
        }
        auto f = host.acquire(!screenshot);
        if (!f) {
            continue;
        }
        if (settings.size.width != host.extent.width ||
            settings.size.height != host.extent.height) {
            buildScene(host.extent);
        }
        auto now = Clock::now();
        auto dtNs = std::chrono::duration_cast<std::chrono::nanoseconds>(now - lastTick).count();
        lastTick = now;
        if (submitted && dtNs > 0) {
            stats.push(dtNs * 1.e-6, &f->report);
        }
        bool playing = !paused && host.focused();
        devices.frame(dtNs * 1.e-9, host.focused());
        std::optional<traveler::AircraftState> current;
        traveler::Airfield site(*approach);
        TravelerMode mode = TravelerMode::approach;
        if (live) {
            Speed speed =
                playing && !firstLive ? static_cast<Speed>(int(4. * rate)) : Speed::paused;
            firstLive = false;
            devices.prepare(live->clock, dtNs, speed);
            live->clock.advance(dtNs, speed, [&](int64_t) {
                if (live->step(devices.sample(Devices::Throttle::rate), site)) {
                    devices.reset();
                    head.reset();
                    setLook(false);
                    zoomScale = 1.;
                    ++segment;
                }
            });
            elapsed = live->time();
            current.emplace(live->preview(site));
            mode = live->recovery                     ? TravelerMode::recovery
                   : current->flight.flapTarget >= .5 ? TravelerMode::flaps
                                                      : TravelerMode::flight;
        } else {
            devices.prepare({}, dtNs, Speed::paused);
            if (playing) {
                elapsed += std::min(dtNs, Timeline::limit) * 1.e-9 * rate;
                if (elapsed >= Approach::length) {
                    elapsed = std::fmod(elapsed, Approach::length);
                    ++segment;
                }
            }
        }
        auto view = current ? current->seat.view(current->flight, settings.compensation)
                            : approach->sample(elapsed, settings.compensation);
        head.apply(view.camera, dtNs, SDL_GetTicks(), .0022 / zoomScale, glasses);
        if (zoomScale != 1.) {
            view.camera.verticalFov =
                2. * std::atan(std::tan(view.camera.verticalFov * .5) / zoomScale);
        }
        if (audible && !paused && host.focused()) {
            sound = traveler::listen(view, *approach, segment, glasses);
            if (current) {
                traveler::applyLoads(sound, *current, live->recovery != 0);
            }
            audio.update(sound);
        }
        if (screenshot) {
            f->screen.view = VK_NULL_HANDLE;
        }
        f->begin();
        approach->record(*f, *imager, view, elapsed, glasses);
        FlightdeckData overlay{.performance = settings.profile,
                               .timing = &stats,
                               .hints = !settings.hideHints,
                               .glasses = glasses,
                               .azerty = azerty,
                               .traveler = mode};
        if (!screenshot && deck.draw(*f, imager->final, overlay)) {
            f->mark("overlays");
        }
        Buffer png;
        if (screenshot) {
            png.create(host.gpu, 4ull * settings.size.width * settings.size.height,
                       VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
            imager->final.readback(f->cmd, png);
        }
        host.present(imager->final);
        ++submitted;
        if (screenshot) {
            auto file = airfieldFileName(".png");
            f->wait();
            savePng(file.c_str(), settings.size, png);
            printf("Saved %s\n", file.c_str());
            lastTick = Clock::now();
        }
        if (!host.focused()) {
            SDL_WaitEventTimeout(nullptr, 30);
        }
    }
    setLook(false);
    host.drain();
    auto report = stats.stats();
    if (report.samples) {
        printf("Kerrville · Wall ms median %.3f p99 %.3f · GPU mean %.3f ms · %u intervals · "
               "%llu stereo frames\n",
               report.p50, report.p99, stats.gpu().mean(), report.samples,
               (unsigned long long)audio.rendered());
    }
    return openMenu;
}

bool runFjords(Host &host, Flightdeck &deck, Settings &settings) {
    auto start = Clock::now();
    SDL_SetWindowTitle(host.window,
                       "ExploraFly3 " EXPLORAFLY_VERSION "    /    Westland Wyvern S.4");
    Terrain field;
    loadWorld(field, settings);
    if (host.extent.width && host.extent.height) {
        settings.size = host.extent;
    }
    Journey trip(field, settings);
    Devices devices(host.window);
    Renderer renderer;
    renderer.create(host.gpu, field, settings.size);
    trip.surface.lakes = &renderer.contactLakes;
    Audio audio;
    bool enabled = !settings.mute && audio.open();
    if (!settings.mute && !enabled) {
        fprintf(stderr, "Audio unavailable. %s\n", SDL_GetError());
    }
    Telemetry stats;
    Timeline timeline;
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
    printf("Ready in %.2f s · %ux%u · %.*s · M menu · F1 controls · F2 timings · Esc quit\n",
           std::chrono::duration<double>(lastTick - start).count(), settings.size.width,
           settings.size.height, int(trip.location().size()), trip.location().data());
    fflush(stdout);
    bool quit = false, openMenu = false;
    bool azerty = SDL_GetKeyFromScancode(SDL_SCANCODE_A) == SDLK_q;
    auto events = [&] {
        devices.liveView(!trip.player);
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_KEYMAPCHANGED) {
                azerty = SDL_GetKeyFromScancode(SDL_SCANCODE_A) == SDLK_q;
            }
            if (event.type == SDL_KEYDOWN && !event.key.repeat &&
                event.key.keysym.scancode == SDL_SCANCODE_M) {
                openMenu = true;
            }
            host.handle(event);
            devices.handle(event);
            quit |= isWindowClose(event, host.window);
        }
    };
    while (!quit && !openMenu && (!settings.frames || submitted < settings.frames)) {
        events();
        if (quit || openMenu) {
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
        if (quit || openMenu || action.quit) {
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
        bool steer = false;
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
            bool inspecting = trip.inspectChart(action.chart, dt * 1.e-9);
            if (!inspecting) {
                steer = !paused && trip.scene.sensor.glasses && !action.mouse.data.empty();
                if (!steer) {
                    trip.look(action.pan, action.tilt, action.zoom);
                }
            }
            if (paused && (trip.scene.sensor.glasses || trip.rig.mount == 0) &&
                (inspecting || action.forward || action.pan != 0. || action.tilt != 0.)) {
                trip.snapLook();
            }
        }
        bool frozen = paused || !host.focused() || trip.finished();
        auto simSpeed = frozen ? Speed::paused : speed;
        devices.prepare(timeline, dt, simSpeed);
        LookPackets::Path sweep(action.mouse, timeline, dt, simSpeed);
        auto tick = [&](int64_t) {
            if (steer) {
                auto d = sweep.tick();
                trip.look(d.x, d.y, 0.);
            }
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
        // Include unfinished-tick motion and the stick. Zoom applies
        // once after the frame's relative counts at the old focal length.
        if (steer) {
            trip.look(action.pan - sweep.used.x, action.tilt - sweep.used.y, action.zoom);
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
    return openMenu;
}

void flyLive(Settings settings) {
    Host host;
    host.open("ExploraFly3 " EXPLORAFLY_VERSION "    /    Select Map",
              int(settings.size.width), int(settings.size.height), settings.fullscreen,
              settings.sync, true);
    if (host.extent.width && host.extent.height) {
        settings.size = host.extent;
    }
    HostDrain drain{host};
    Image seed;
    seed.create(host.gpu, {64, 64}, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Flightdeck deck;
    deck.create(host.gpu, seed);
    int selection = settings.map == StartMap::airfield ? 1 : 0;
    StartMap active = settings.map;
    while (true) {
        if (active == StartMap::menu) {
            active = showMenu(host, deck, settings, selection);
            if (active == StartMap::menu) {
                break;
            }
        }
        bool backToMenu = false;
        if (active == StartMap::fjords) {
            backToMenu = runFjords(host, deck, settings);
        } else {
            backToMenu = runAirfield(host, deck, settings);
        }
        if (!backToMenu || settings.frames) {
            break;
        }
        active = StartMap::menu;
    }
}
} // namespace
} // namespace fly

int main(int argc, char **argv) try {
    auto settings = fly::arguments(argc, argv);
    if (!settings.offline() || settings.map != fly::StartMap::airfield) {
        puts("Adapted terrain © Kartverket and Náttúrufræðistofnun CC BY 4.0 · "
             "Contains modified Copernicus Sentinel data 2018, 2022 and 2026 · assets/SOURCES.md");
    }
    if (!settings.offline() || settings.map == fly::StartMap::airfield) {
        puts("Kerrville · USGS 3DEP and USDA NAIP · assets/SOURCES.md");
    }
    if (settings.offline()) {
        fly::exportFlight(settings);
    } else {
        fly::flyLive(settings);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "ExploraFly3 · %s\n", e.what());
    return 1;
}
