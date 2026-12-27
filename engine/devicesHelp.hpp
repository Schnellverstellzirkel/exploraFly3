#pragma once
#include <string_view>

namespace fly {
struct DeviceHint {
    std::string_view key, action;
};

// Physical key positions, labelled for QWERTY.
inline constexpr DeviceHint deviceHelp[] = {
    {"", "Flight (QWERTY)"},
    {"W / S", "Pitch down / up"},
    {"A / D", "Roll left / right"},
    {"Q / E", "Yaw left / right"},
    {"Hold Shift", "Mach 3 boost"},
    {"PgUp / PgDn", "Throttle + / -"},
    {"Space", "Airbrake"},
    {"G", "Cruise / glide"},
    {"L", "Hold level"},
    {"H", "Keyboard assist"},
    {"[ / ]", "Half / double time"},
    {"R", "Reset flight"},
    {"Tab", "Next region"},
    {"", "View"},
    {"C", "Cockpit / chase"},
    {"1 - 6", "Select camera"},
    {"Right click", "Toggle free look"},
    {"Middle click", "Center view"},
    {"Wheel", "Zoom"},
    {"Hold N", "Check cockpit map"},
    {"", "System"},
    {"P / Period", "Pause / step"},
    {"F1", "Help"},
    {"F2 / F3", "FPS / telemetry"},
    {"F4", "Glasses camera"},
    {"F5", "Screenshot"},
    {"F6 / F7", "Record / play"},
    {"F8", "Control hints"},
    {"F11 / V", "Fullscreen / VSync"},
    {"Esc", "Quit"},
    {"", "Gamepad"},
    {"Left stick", "Pitch / roll"},
    {"Right stick", "Look around"},
    {"LT / RT", "Yaw left / right"},
    {"LB / RB", "Throttle - / +"},
    {"B / X", "Airbrake / level"},
    {"A / Y", "View / center"},
    {"Start / Back", "Pause / region"},
    {"D-pad up/dn", "Zoom"},
};
} // namespace fly
