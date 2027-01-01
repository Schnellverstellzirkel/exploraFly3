#include "journey.hpp"
#include "eyewear.hpp"
#include "chase.hpp"
#include "terrain_sound.hpp"
#include <filesystem>
#include <stdexcept>
#include <cstdio>

namespace fly {
namespace {
using itinerary::routes;
constexpr std::array layout{Region::skye,   Region::olden, Region::canyon,
                            Region::tundra, Region::fjord, Region::dunes};

struct CloudPreset {
    double base, cover;
};

// Richer volumetric cloud presets across playable routes so launches open with
// sculptural, sunlit cloudscapes while preserving regional climate character.
constexpr std::array<CloudPreset, routes.size()> routeClouds{{
    {2150, .38}, // Oldedalen (was cover 0.00)
    {2100, .38}, // Geiranger bend (was .18)
    {1520, .34}, // Storr coast (was .18)
    {2650, .24}, // Namib dawn (was .06)
    {2450, .34}, // Green River (was .15)
    {2150, .38}, // Morsardalur (was .14)
    {2200, .38}, // Oldevatnet (was .18)
    {2220, .44}, // Vatnedalsvatnet (was .40)
    {1780, .36}, // Quiraing (was .25)
    {2650, .26}, // Sossusvlei (was .08)
    {2550, .32}, // White Rim (was .07)
    {1960, .40}, // Icefall (was .27)
}};

std::string path(Region region) {
    return "assets/" + std::string(filenames.at(unsigned(region)));
}

TraceView initialView(uint32_t location, double aspect) {
    if (location >= mounts.size()) {
        throw std::invalid_argument("Unknown camera");
    }
    if (location == 0) {
        return {location, 0, 0, actionFov(aspect, eyewear::wide), 0};
    }
    if (location == 4) {
        return {location, 0, 0, actionFov(aspect, rad(72)), 17.4};
    }
    if (location == 5) {
        return {location, rad(121), rad(-12), actionFov(aspect, rad(49)), 22.};
    }
    return {location, 0, 0, actionFov(aspect), 0};
}

Camera observer(const Terrain &field, const AirView &frame, const TraceView &control,
                const RigStabilizer &rig, ContactSurface surface) {
    if (control.mount < 4) {
        auto local = mount(Mount(control.mount))
                         .camera(frame, control.verticalFov, control.pan, control.tilt);
        return rig.apply(local, frame.axes);
    }
    const auto body = frame.axes;
    const bool following = control.mount == 4;
    Axes look;
    double distance = control.distance;
    if (following) {
        look =
            chase::look(body, control.rollOffset, rig.filteredRates(), control.pan, control.tilt);
        distance = chase::distance(distance, control.rollOffset);
    } else {
        double heading = std::atan2(body.forward.x, body.forward.y);
        look = orientation(heading + control.pan, control.tilt);
    }
    auto basis = following ? chase::level(body, control.rollOffset) : body;
    Point target = frame.centre + basis.world({0, -.52, .40});
    Point eye = target - look.forward * distance;
    // Keep an external camera out of the land when skimming a cliff.
    // The test is in metres and does not change the aircraft trajectory.
    auto adjusted = cameraGroundEye(field, target, eye, .60, surface);
    if (norm2(adjusted - eye) > 0.) {
        eye = adjusted;
        look.forward = unit(target - eye, look.forward);
        look.right = unit(cross(look.forward, look.up), look.right);
        look.up = cross(look.right, look.forward);
    }
    return {eye, followFrame(look, control.verticalFov, following), control.verticalFov, .075};
}
} // namespace

void loadWorld(Terrain &field, const Settings &settings) {
    if (settings.single) {
        auto asset = path(routes.at(settings.route).region);
        const char *name = asset.c_str();
        // Keep the coordinates identical when exporting an atlas trace of
        // a single island. Air, waves and camera stay in the same frame.
        auto slot = std::find(layout.begin(), layout.end(), routes.at(settings.route).region) -
                    layout.begin();
        field.load({&name, 1}, 1, {(slot % 3 - 1) * regionWidth, (slot / 3 - 1) * regionWidth, 0});
        return;
    }
    std::array<std::string, 6> assets;
    std::array<const char *, 6> names{};
    bool hasEasternPair = false;
    for (unsigned i = 0; i < layout.size(); i++) {
        auto file = path(layout[i]);
        if (!std::filesystem::exists(file)) {
            continue;
        }
        assets[i] = file;
        names[i] = assets[i].c_str();
        hasEasternPair |= i % 3 == 2;
    }
    Point southwest{-regionWidth, -regionWidth, 0};
    if (!hasEasternPair) {
        const char *partial[]{names[0], names[1], names[3], names[4]};
        field.load(partial, 2, southwest);
    } else {
        field.load(names, 3, southwest);
    }
}

Journey::Journey(const Terrain &world, const Settings &settings) : field(world) {
    aspect = double(settings.size.width) / settings.size.height;
    select(settings.mount);
    scene.sensor = {true, settings.compensation, 0.};
    scene.sensor.glasses = settings.glasses;
    launchAt(settings.route);
    if (!settings.replay.empty()) {
        log.emplace(Trace::load(settings.replay.c_str()));
        log->verify();
        play();
        if (settings.glasses && !scene.sensor.glasses) {
            toggleGlasses();
        }
    }
    if (!settings.record.empty()) {
        beginRecording();
    }
}

std::string_view Journey::location() const {
    return routes.at(route).name;
}

void Journey::launchAt(uint32_t chosen) {
    leaveReplay();
    const auto &start = routes.at(chosen);
    auto point = start.position(field);
    if (!point) {
        throw std::runtime_error("Requested location is missing from this world");
    }
    route = chosen;
    scene.light.sun = wind.sun = start.sun();
    scene.wind = wind.breeze;
    scene.weather.wind = wind.aloft();
    const auto weather =
        chosen < routeClouds.size() ? routeClouds[chosen] : CloudPreset{start.base, start.cover};
    scene.weather.base = weather.base;
    scene.weather.cover = weather.cover;
    startFlight(*point, start.bearing, start.slope, start.bank);
}

void Journey::startFlight(Point point, double bearing, double slope, double bank) {
    command = {};
    double t = tick * Timeline::step;
    aircraft = launch(point, bearing, slope, bank, 125., wind.sample(field, point, t));
    if (sweepTerrain(field, aircraft, aircraft, surface)) {
        point = safeLaunch(field, point, bearing, surface);
        aircraft = launch(point, bearing, 0., 0., 125., wind.sample(field, point, t));
    }
    stabilization = RigStabilizer(aircraft.rates);
    rig.rollOffset = rig.mount == 4 ? chase::initial(aircraft.pose.axes()) : 0.f;
    head = HeadMotion(rig.pan, rig.tilt);
    rig.snap = false;
    cut = true;
    ++resets;
    ++sound.segment;
    append(true);
}

void Journey::nextRoute() {
    for (size_t i = 1; i <= routes.size(); ++i) {
        uint32_t target = (route + i) % routes.size();
        if (routes[target].position(field)) {
            launchAt(target);
            return;
        }
    }
    throw std::runtime_error("No air start available in this world");
}

void Journey::select(uint32_t id) {
    glance.reset();
    float correction = rig.mount == 4 ? rig.rollOffset : chase::initial(aircraft.pose.axes());
    rig = initialView(id, aspect);
    if (id == 4) {
        rig.rollOffset = correction;
    }
    snapLook();
    cut = true;
}

void Journey::toggleGlasses() {
    scene.sensor.glasses = !scene.sensor.glasses;
    if (player) {
        playbackGlasses = scene.sensor.glasses;
    } else if (rig.mount != 0) {
        snapLook();
    }
    cut = true;
}

void Journey::recenter() {
    if (glance) {
        rig.verticalFov = 2 * std::atan(glance->ratio / aspect);
        glance.reset();
    }
    auto base = initialView(rig.mount, aspect);
    rig.pan = base.pan;
    rig.tilt = base.tilt;
    cut |= !(scene.sensor.glasses || rig.mount == 0);
}

void Journey::snapLook() {
    head = HeadMotion(rig.pan, rig.tilt);
    rig.snap = scene.sensor.glasses || rig.mount == 0;
}

void Journey::look(double dx, double dy, double zoom) {
    if (dx == 0. && dy == 0. && zoom == 0.) {
        return;
    }
    double ratio = eyewear::focalRatio(rig.verticalFov, aspect);
    double gain = eyewear::lookGain(ratio);
    if (rig.mount == 0) {
        rig.pan = std::clamp(rig.pan + dx * gain, -HeadMotion::panStop, HeadMotion::panStop);
        rig.tilt = std::clamp(rig.tilt + dy * gain, HeadMotion::lowStop, HeadMotion::highStop);
    } else {
        rig.pan = std::remainder(rig.pan + dx * gain, 2 * pi);
        rig.tilt = std::clamp(rig.tilt + dy * gain, rad(-84), rad(84));
    }
    if (zoom != 0.) {
        rig.verticalFov = eyewear::setZoom(ratio, zoom, aspect);
    }
}

bool Journey::inspectChart(bool held, double dt) {
    if (rig.mount != 0 || player || (!held && !glance)) {
        return false;
    }
    if (!glance) {
        glance.emplace(Glance{rig.pan, rig.tilt, eyewear::focalRatio(rig.verticalFov, aspect)});
    }
    auto &g = *glance;
    // Solve the point of regard through the same eyes, neck and
    // shoulder chain as in flight, with neutral seat loading.
    static const V3 target = [] {
        double pan = 0, tilt = 0;
        for (int i = 0; i < 8; i++) {
            AirView seat;
            HeadMotion rider(pan, tilt);
            rider.advance({}, {}, pan, tilt, true, 3.);
            seat.pilot = seated::solve(rider, {}, rider.turn.value);
            auto lens = eyewear::mounted(seat, rad(20));
            V3 delta = Point{} + wyvern::chartCentre - lens.eye, f = lens.axes.forward;
            pan += std::atan2(delta.x, delta.y) - std::atan2(f.x, f.y);
            tilt += std::atan2(delta.z, std::hypot(delta.x, delta.y)) - std::asin(f.z);
        }
        return V3{pan, tilt, 0.};
    }();
    rig.pan = held ? target.x : g.pan;
    rig.tilt = held ? target.y : g.tilt;
    // Give the neck a head start. Interpolate focal length in stops, in
    // the same domain as wheel zoom. Short taps reverse without a cut.
    g.progress = std::clamp(g.progress + std::max(0., dt) * (held ? 2.5 : -4.5), 0., 1.);
    double t = g.progress * g.progress * (3 - 2 * g.progress);
    double close = std::max(std::tan(rad(8)), aspect * std::tan(rad(10.5)));
    double ratio = g.ratio * std::pow(close / g.ratio, t);
    rig.verticalFov = 2 * std::atan(ratio / aspect);
    if (!held && g.progress == 0) {
        glance.reset();
    }
    return true;
}

void Journey::resize(VkExtent2D extent) {
    double next = double(extent.width) / extent.height;
    if (next == aspect) {
        return;
    }
    rig.verticalFov = 2. * std::atan(std::tan(.5 * rig.verticalFov) * aspect / next);
    aspect = next;
    cut = true;
}

TraceInput Journey::input() const {
    auto state = TraceWorld::capture(scene, uint32_t(routes.at(route).region), 0., exposure);
    state.route = route;
    state.strength = wind.strength;
    state.turbulence = wind.turbulence;
    auto view = rig;
    if (!player) {
        view.pursuit = scene.sensor.glasses;
    }
    return {command, view, state};
}

void Journey::beginRecording() {
    leaveReplay();
    log.emplace();
    log->begin(aircraft, input(), tick, stabilization.memory(),
               (scene.sensor.glasses || rig.mount == 0) ? &head : nullptr);
    recording = true;
    full = false;
}

void Journey::append(bool discontinuity) {
    if (recording && !full) {
        full = !log->push(aircraft, input(), discontinuity, tick,
                          (scene.sensor.glasses || rig.mount == 0) ? &head : nullptr);
    }
}

void Journey::save(const char *file) {
    if (!recording) {
        return;
    }
    log->save(file);
    printf("Saved %u ticks to %s%s\n", log->ticks(), file, full ? " (buffer full)" : "");
    recording = full = false;
}

void Journey::restore(const TraceSample &state) {
    aircraft = state.aircraft;
    auto &p = state.input;
    bool reset = state.cut || rig.mount != p.view.mount;
    command = p.pilot;
    rig = p.view;
    if (rig.mount >= mounts.size()) {
        throw std::runtime_error("Unknown replay mount");
    }
    if (p.world.route != route && p.world.route < routes.size() &&
        uint32_t(routes[p.world.route].region) == p.world.region &&
        routes[p.world.route].position(field)) {
        route = p.world.route;
    } else if (unsigned(routes[route].region) != p.world.region) {
        auto it = std::find_if(routes.begin(), routes.end(), [&](const auto &r) {
            return unsigned(r.region) == p.world.region && r.position(field);
        });
        if (it == routes.end()) {
            throw std::runtime_error("Replay needs another survey region");
        }
        route = uint32_t(it - routes.begin());
    }
    const bool lastMode = scene.sensor.glasses;
    state.apply(scene, true);
    if (playbackGlasses) {
        scene.sensor.glasses = *playbackGlasses;
    }
    reset |= lastMode != scene.sensor.glasses;
    wind.sun = scene.light.sun;
    wind.breeze = scene.wind;
    wind.strength = p.world.strength;
    wind.turbulence = p.world.turbulence;
    tick = state.tick;
    stabilization = state.stabilization;
    head = state.head;
    rig.snap = false;
    cut |= reset;
}

bool Journey::play() {
    if (!log || recording) {
        return false;
    }
    glance.reset();
    player.emplace(*log);
    seek(0);
    return true;
}

void Journey::seek(uint32_t offset) {
    if (!player || offset > log->ticks()) {
        throw std::out_of_range("Requested time outside replay");
    }
    restore(player->at(offset));
    ++sound.segment;
    index = offset;
    cut = true;
}

bool Journey::finished() const {
    return player && index >= log->ticks();
}

void Journey::leaveReplay() {
    if (!player) {
        return;
    }
    scene.sensor = player->at(index).input.world.sensor;
    if (playbackGlasses) {
        scene.sensor.glasses = *playbackGlasses;
    }
    playbackGlasses.reset();
    player.reset();
    cut = true;
}

void Journey::step(Pilot p) {
    if (player) {
        if (finished()) {
            return;
        }
        const auto &state = player->at(++index);
        restore(state);
        if (state.cut) {
            ++sound.segment;
        }
        return;
    }
    double dt = Timeline::step;
    command = p;
    Airframe prior = aircraft;
    Point middle = aircraft.location + aircraft.velocity * (.5 * dt);
    integrate(aircraft, p, wind.sample(field, middle, (double(tick) + .5) * dt), dt);
    ++tick;
    if (auto hit = sweepTerrain(field, prior, aircraft, surface)) {
        auto restart = safeRecovery(field, prior, hit, surface);
        startFlight(restart.point, restart.yaw, restart.slope, 0.);
        return;
    }
    if (rig.mount == 4) {
        rig.rollOffset = chase::advance(rig.rollOffset, prior.pose, aircraft.pose, dt);
    }
    stabilization.advance(aircraft.rates);
    if (scene.sensor.glasses || rig.mount == 0) {
        if (rig.snap) {
            head = HeadMotion(rig.pan, rig.tilt);
        } else {
            head.advance(prior, aircraft, rig.pan, rig.tilt, rig.mount == 0, dt,
                         scene.sensor.glasses);
        }
    }
    append(false);
    rig.snap = false;
}

void Journey::sample(double fraction) {
    shown = aircraft;
    auto stable = stabilization;
    double lead = (finished() ? 0. : fraction) * Timeline::step;
    if (lead > 0.) {
        integrate(shown, command, aircraft.wind, lead);
        // Keep the fractional display pose on the visible side of a
        // pending strike. Only a canonical physics tick can restart.
        if (auto hit = sweepTerrain(field, aircraft, shown, surface)) {
            lead *= hit.fraction;
            shown = aircraft;
            integrate(shown, command, aircraft.wind, lead);
        }
        stable.advance(shown.rates, lead);
    }
    const auto *recorded = player ? &player->at(index).input.world : nullptr;
    double offset = recorded ? recorded->timeOffset : 0.;
    scene.time = double(tick) * Timeline::step + lead + offset;
    auto &a = scene.aircraft;
    a = airView(shown, rig.mount == 0);
    double ground = contactHeight(field, a.centre, surface);
    a.clearance = std::max(0., a.centre.z - ground);
    TraceView view = rig;
    if (view.mount == 4 && lead > 0.) {
        view.rollOffset = chase::advance(view.rollOffset, aircraft.pose, shown.pose, lead);
    }
    HeadMotion rider = head;
    if ((scene.sensor.glasses || view.mount == 0) && lead > 0.) {
        // Predict once from the canonical neck state, just as for
        // the airframe. Rendering cannot feed back into the next tick.
        rider.advance(aircraft, shown, view.pan, view.tilt, view.mount == 0, lead,
                      player ? view.pursuit : scene.sensor.glasses);
    }
    if (view.mount == 0) {
        scene.camera = eyewear::cockpit(a, view.verticalFov, rider, stable, scene.time,
                                         scene.sensor.glasses ? &shown : nullptr);
    } else {
        // The person in a chase shot scans into a turn independently
        // of a spectator orbiting outside the aircraft.
        V3 rates = stable.filteredRates();
        double scan = HeadMotion::soft(-rates.z * 4. + rates.y * .52 - .55 * a.axes.right.z);
        double check = rad(31.) * scan;
        HeadMotion flying(check, rad(4.) * std::abs(scan));
        a.pilot = seated::solve(flying, {}, {rad(3.) * a.controls.pitch, -.15 * a.axes.right.z, 0.},
                                stable.headTurn());
        // A clean exterior recording contains direct angles. Enabling
        // glasses in playback cannot recover an unrecorded motor path.
        if (scene.sensor.glasses && (!recorded || recorded->sensor.glasses)) {
            view.pan = rider.pan.value;
            view.tilt = rider.tilt.value;
        }
        scene.camera = observer(field, a, view, stable, surface);
        if (scene.sensor.glasses) {
            eyewear::motion(scene.camera, a, scene.time, view.mount, rates, rider);
        }
    }
    // The lens sits to the left of the face. Both the ears and the array
    // follow the physical head, independent of digital stabilization.
    Camera listener = scene.camera;
    if (a.cockpit) {
        listener.eye = a.centre + a.axes.world(a.pilot.onHead(PilotPose::skull));
        listener.axes.right = a.axes.world(a.pilot.head * east);
    }
    auto observation = soundOf(shown, listener, a.cockpit, a.clearance, ground == 0.);
    constexpr double hub = .5 * (wyvern::frontRotor + wyvern::rearRotor);
    acoustics::ImageSource prop(a.centre + a.axes.forward * hub, listener.eye, listener.axes.right,
                                shown.velocity - shown.wind, observation.soundSpeed);
    prop.landscape(observation, [&](Point p) { return field.ground(p); });
    observation.segment = sound.segment;
    observation.glasses = scene.sensor.glasses;
    sound = observation;
}

void Journey::render(Frame &frame, Renderer &renderer) {
    if (cut) {
        renderer.optics.reset();
        cut = false;
    }
    renderer.record(frame.begin(), frame.index, field, scene, &frame);
    exposure = renderer.optics.exposure;
    if (recording && !full) {
        full = !log->stamp(exposure);
    }
}
} // namespace fly
