// Compare the offline selector with live route changes. No GPU or audio device.
#include "journey.hpp"
#include "rig.hpp"
#include "trial.hpp"
#include <algorithm>
#include <cstdio>
using namespace fly;
using namespace fly::itinerary;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void compare(Journey &game, unsigned index) {
    auto &r = routes[index];
    require(game.route == index && game.location() == r.name && game.cut, "Wrong jump");
    require(length(game.scene.light.sun - r.sun()) < 1.e-12 &&
                std::abs(game.scene.weather.base - r.base) < .001 &&
                std::abs(game.scene.weather.cover - r.cover) < 1.e-6,
            "Wrong weather");
    auto resets = game.resets;
    double t = game.tick * Timeline::step;
    Flight trial(game.field, r, t);
    RigStabilizer rig(trial.a.rates);
    double pos = 0., lens = 0., eye = 0.;
    for (int i = 0; i <= 75 * Timeline::hz; ++i) {
        if (i) {
            game.step({.agile = true});
            trial.step();
            rig.advance(trial.a.rates);
        }
        require(game.resets == resets, "Unexpected reset");
        auto delta = length(game.aircraft.location - trial.a.location);
        require(delta < .000001, "Flight paths diverged");
        pos = std::max(pos, delta);
        if (i % (15 * Timeline::hz)) {
            continue;
        }
        for (double fraction : {0., .5}) {
            auto display = trial.a;
            auto stable = rig;
            if (fraction) {
                double lead = Timeline::step * fraction;
                integrate(display, game.command, display.wind, lead);
                stable.advance(display.rates, lead);
            }
            for (auto id : {Mount::cockpit, Mount::fin, Mount::port, Mount::starboard}) {
                game.select(unsigned(id));
                game.sample(fraction);
                auto view =
                    observe(airView(display, id == Mount::cockpit), id, stable, game.aspect);
                auto &actual = game.scene.camera;
                auto err = std::max({length(actual.axes.forward - view.axes.forward),
                                     length(actual.axes.up - view.axes.up),
                                     std::abs(actual.verticalFov - view.verticalFov)});
                auto offset = length(actual.eye - view.eye);
                require(err < 1.e-10 && offset < .000001, "Mounted cameras diverged");
                lens = std::max(lens, err);
                eye = std::max(eye, offset);
            }
        }
    }
    std::printf("%-20.*s t %6.1f s · position %.3g m · eye %.3g m · frame %.3g\n",
                int(r.name.size()), r.name.data(), t, pos, eye, lens);
    game.step({.pitch = .2, .roll = -.3, .surge = true, .agile = true});
    require(game.command.pitch == .2 && game.command.roll == -.3 && game.aircraft.boost > 0.,
            "Lost pilot input");
    game.cut = false;
    game.nextRoute();
    require(game.command.pitch == 0 && game.command.roll == 0 && !game.command.surge &&
                game.aircraft.boost == 0.,
            "Stale input after jump");
}
} // namespace

int main() try {
    {
        Terrain atlas;
        Settings settings;
        loadWorld(atlas, settings);
        Journey game(atlas, settings);
        for (unsigned i = 0; i < routes.size(); ++i) {
            compare(game, i);
        }
        require(game.route == 0, "Atlas wrap failed");
    }
    for (auto region : layout) {
        auto first = std::find_if(routes.begin(), routes.end(),
                                  [=](const auto &r) { return r.region == region; });
        require(first != routes.end(), "Missing region");
        Terrain field;
        Settings settings;
        settings.route = unsigned(first - routes.begin());
        settings.single = true;
        loadWorld(field, settings);
        Journey game(field, settings);
        game.nextRoute();
        require(game.route != settings.route && routes[game.route].region == region,
                "Did not find alternate");
        game.nextRoute();
        require(game.route == settings.route, "Single island wrap failed");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
