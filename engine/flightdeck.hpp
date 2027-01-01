#pragma once
#include "frames.hpp"
#include <array>
#include <limits>
#include <memory>
#include <string_view>

namespace fly {
struct Airframe;
class Telemetry;

struct MenuBox {
    int x{}, y{}, w{}, h{};

    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

enum class TravelerMode { off, approach, flight, flaps, recovery };

struct FlightdeckData {
    bool help{}, performance{}, telemetry{};
    const Airframe *aircraft{};
    double agl = std::numeric_limits<double>::quiet_NaN(); // metres above the local surface
    const Telemetry *timing{};
    // Empty status selects the aircraft's current flight mode.
    std::string_view status;
    std::string_view credit = "Survey credits and licences   /   assets/SOURCES.md";
    bool hints{}, glasses{}, azerty{};
    int menuSelection = -1; // 0 = Fjords & World, 1 = Kerrville Airfield, -1 = off
    TravelerMode traveler{};
    std::string_view menuStatus;
};

// Independent of render size and temporal history. Create once per device.
// Call after the display pass and before present or screenshot readback.
class Flightdeck {
  public:
    Flightdeck();
    ~Flightdeck();
    void create(const Gpu &gpu, const Image &final);
    bool draw(Frame &frame, const Image &final, const FlightdeckData &data);
    static std::array<MenuBox, 2> menuCards(VkExtent2D size);

  private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace fly
