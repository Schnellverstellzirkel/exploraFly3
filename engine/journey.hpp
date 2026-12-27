#pragma once
#include "contact.hpp"
#include "itinerary.hpp"
#include "mount.hpp"
#include "renderer.hpp"
#include "rhythm.hpp"
#include "sound.hpp"
#include "trace.hpp"
#include <optional>
#include <string>

namespace fly {
constexpr std::array<std::string_view, 6> mounts{"cockpit",   "fin",   "port",
                                                 "starboard", "chase", "orbit"};

enum class StartMap { menu, fjords, airfield };

struct Settings {
    VkExtent2D size{1440, 810};
    StartMap map = StartMap::menu;
    uint32_t route = 0, mount = 4;
    bool single{}, fullscreen{}, sync{}, mute{}, help{}, profile{}, instruments{}, nvenc{};
    bool glasses{}, airfieldGlasses = true, hints{}, hideHints{};
    unsigned frames{}, rate = 60;
    double seconds = 6., start{}, compensation{};
    std::string capture, record, replay, film;

    bool offline() const { return !film.empty() || !capture.empty(); }
};

// The canonical state advances only at whole physics ticks. Sampling the
// output camera, including the fractional lookahead, cannot change it.
struct Journey {
    const Terrain &field;
    ContactSurface surface;
    Airframe aircraft, shown;
    Scene scene;
    TraceView rig;
    Pilot command;
    Wind wind;
    RigStabilizer stabilization;
    HeadMotion head;
    SoundState sound;
    uint32_t route{}, index{};
    int64_t tick{};
    double aspect{};
    bool cut = true;
    std::optional<Trace> log;
    std::optional<Playback> player;
    std::optional<bool> playbackGlasses;
    bool recording{}, full{};
    unsigned resets{};
    Exposure exposure;
    explicit Journey(const Terrain &world, const Settings &settings);
    void launchAt(uint32_t chosen);
    void nextRoute();
    void select(uint32_t mount);
    void recenter();
    void snapLook();
    void toggleGlasses();
    void look(double dx, double dy, double zoom);
    bool inspectChart(bool held, double dt);
    void resize(VkExtent2D extent);
    void beginRecording();
    void save(const char *path);
    bool play();
    void seek(uint32_t offset);
    void leaveReplay();
    bool finished() const;
    void step(Pilot input);
    void sample(double fraction);
    void render(Frame &frame, Renderer &renderer);
    std::string_view location() const;

  private:
    struct Glance {
        double pan, tilt, ratio, progress{};
    };
    std::optional<Glance> glance;
    void startFlight(Point point, double bearing, double slope, double bank);
    void restore(const TraceSample &state);
    void append(bool discontinuity);
    TraceInput input() const;
};

void loadWorld(Terrain &field, const Settings &settings);
void exportFlight(const Settings &settings);
} // namespace fly
