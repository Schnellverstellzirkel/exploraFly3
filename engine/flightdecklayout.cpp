#include "flightdecklayout.hpp"
#include "devicesHelp.hpp"
#include "flight.hpp"
#include "telemetry.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace fly::deck {
namespace {
constexpr double none = std::numeric_limits<double>::quiet_NaN();

float channel(double value) {
    return std::isfinite(value) ? float(std::clamp(value, -1., 1.)) : 0.f;
}

constexpr uint32_t pack(int x, int y) {
    return uint32_t(x) | uint32_t(y) << 16;
}

constexpr uint32_t ink(uint32_t r, uint32_t g, uint32_t b) {
    return r | (g << 8) | (b << 16);
}

// Linear-light tints. All text contrasts with the paper even over white.
constexpr uint32_t white = ink(222, 233, 239), silver = ink(112, 149, 171);
constexpr uint32_t mint = ink(60, 211, 170), amber = ink(255, 171, 71);
constexpr uint32_t rule = ink(20, 33, 40);

struct Box {
    int x, y, w, h;

    Box left(int n) {
        Box b{x, y, n, h};
        x += n;
        w -= n;
        return b;
    }

    Box top(int n) {
        Box b{x, y, w, n};
        y += n;
        h -= n;
        return b;
    }
};

enum Align { left, centre, right };

struct Number {
    char value[24];

    std::string_view format(double v, bool sign = false, int digits = 0, bool decimal = false,
                            std::string_view suffix = {}) {
        if (!std::isfinite(v) || std::abs(v) > 999999.) {
            return "--";
        }
        int n = int(std::round(v * (decimal ? 10 : 1)));
        auto p = value;
        if (n < 0 || (n > 0 && sign)) {
            *p++ = n < 0 ? '-' : '+';
        }
        n = std::abs(n);
        int whole = decimal ? n / 10 : n;
        if (digits >= 3 && whole < 100) {
            *p++ = '0';
        }
        if (digits >= 2 && whole < 10) {
            *p++ = '0';
        }
        p = std::to_chars(p, value + sizeof value, whole).ptr;
        if (decimal) {
            *p++ = '.';
            *p++ = char('0' + n % 10);
        }
        p = std::copy(suffix.begin(), suffix.end(), p);
        return {value, size_t(p - value)};
    }
};

struct Sheet {
    Packet &out;
    const Type &type;
    int count{};

    void put(Box b, Shape shape = paper, uint32_t color = 0, int u = 0, int v = 0) {
        // Bound long gutters and graphs so a handful of workgroups never
        // serialise an entire panel. Glyphs normally need a single piece.
        for (int j = 0; j < b.h; j += 64) {
            for (int i = 0; i < b.w; i += 48) {
                if (count >= int(std::size(out.pieces))) {
                    ++count;
                    return;
                }
                out.pieces[count++] = {pack(b.x + i, b.y + j),
                                       pack(std::min(48, b.w - i), std::min(64, b.h - j)),
                                       pack(u + i, v + j), color | (shape << 24)};
            }
        }
    }

    Box inset(Box b, int horizontal, int vertical) {
        put(b.top(vertical));
        auto line = b.top(b.h - vertical);
        put(b);
        put(line.left(horizontal));
        auto result = line.left(line.w - horizontal);
        put(line);
        return result;
    }

    void write(Box b, const Face &face, std::string_view str, uint32_t color = white,
               Align align = left) {
        int width = face.width(str);
        auto font = &face;
        while ((width > b.w || font->height > b.h) && font != type.faces.data()) {
            --font;
            width = font->width(str);
        }
        if (font->height > b.h) {
            put(b);
            return;
        }
        put(b.top((b.h - font->height) / 2));
        auto line = b.top(font->height);
        put(b);
        int gap = std::max(0, line.w - width);
        if (align != left) {
            put(line.left(align == centre ? gap / 2 : gap));
        }
        while (!str.empty()) {
            auto glyph = font->next(str);
            if (glyph.width > line.w) {
                break;
            }
            put(line.left(glyph.width), text, color, glyph.x, glyph.y);
        }
        put(line);
    }
};

using Rows = std::span<const DeviceHint>;
constexpr size_t split = [] {
    for (size_t i = 0; i < std::size(deviceHelp); i++) {
        if (deviceHelp[i].key.empty() && deviceHelp[i].action == "System") {
            return i;
        }
    }
    return std::size(deviceHelp);
}();
static_assert(split > 0 && split < std::size(deviceHelp));

struct Guide {
    const Face *body{}, *title{}, *small{};
    int keys{}, col{}, boxWidth{}, boxHeight{}, gap{}, padding{}, ruleWidth{}, bodyHeight{};
    bool single{};

    void size(const Type &type, int cap, bool stacked) {
        single = stacked;
        body = &type.atMost(cap);
        title = &type.atMost((3 * body->cap + 1) / 2);
        small = &type.atMost((4 * body->cap + 2) / 5);
        gap = body->cap;
        padding = gap * 2;
        ruleWidth = std::max(1, gap / 16);
        keys = 0;
        int widest = 0;
        for (auto &row : deviceHelp) {
            keys = std::max(keys, body->width(row.key));
            widest = std::max(widest, body->width(row.action));
        }
        keys += gap * 2;
        col = keys + widest;
        auto height = [&](Rows rows) {
            int space = 0;
            for (auto &row : rows.subspan(1)) {
                space += row.key.empty() ? gap : 0;
            }
            return int(rows.size()) * body->height + space;
        };
        auto rows = Rows(deviceHelp);
        bodyHeight = single ? height(rows)
                            : std::max(height(rows.first(split)), height(rows.subspan(split)));
        boxWidth = 2 * padding + (single ? col : 2 * col + 3 * gap);
        boxHeight =
            2 * padding + title->height + bodyHeight + 3 * gap + small->height + 2 * ruleWidth;
    }

    void render(Sheet &sheet, Box area, std::string_view credit, bool glasses) const {
        Box page = sheet.inset({area.x + (area.w - boxWidth) / 2, area.y + (area.h - boxHeight) / 2,
                                boxWidth, boxHeight},
                               padding, padding);
        Box titleRow = page.top(title->height);
        sheet.write(titleRow.left(titleRow.w * 2 / 3), *title, guideTitle);
        sheet.write(titleRow, *small, "F1   Close", mint, right);
        sheet.put(page.top(gap));
        sheet.put(page.top(ruleWidth), solid, rule);
        sheet.put(page.top(gap / 2));
        auto lines = page.top(bodyHeight);
        auto column = [&](Box b, Rows rows) {
            for (auto &entry : rows) {
                if (entry.key.empty()) {
                    if (&entry != rows.data()) {
                        sheet.put(b.top(gap));
                    }
                    sheet.write(b.top(body->height), *body, entry.action, mint);
                } else {
                    auto line = b.top(body->height);
                    sheet.write(line.left(keys), *body, entry.key, silver);
                    if (entry.key == "F4") {
                        sheet.write(line, *body, glasses ? "Glasses [ON]" : "Glasses [OFF]",
                                    glasses ? mint : white);
                    } else {
                        sheet.write(line, *body, entry.action);
                    }
                }
            }
            sheet.put(b);
        };
        if (single) {
            column(lines, deviceHelp);
        } else {
            column(lines.left(col), Rows(deviceHelp).first(split));
            sheet.put(lines.left(3 * gap));
            column(lines, Rows(deviceHelp).subspan(split));
        }
        sheet.put(page.top(gap));
        sheet.put(page.top(ruleWidth), solid, rule);
        sheet.put(page.top(page.h - small->height));
        sheet.write(page, *small, credit, silver);
    }
};

struct Scale {
    const Face &body, &label, &number;
    int pad;
    bool wrap;

    Scale(const Type &type, int cap, bool compact = false)
        : body(type.atMost(cap)),
          label(type.atMost(std::min(body.cap, std::max(10, body.cap - 2)))),
          number(type.atMost((body.cap * 4 + 2) / 3)), pad(body.cap * 2 / 3), wrap(compact) {}

    int flightWidth() const { return pad * 2 + body.cap * (wrap ? 24 : 44); }

    int flightHeight() const { return pad * 2 + (label.height + number.height) * (wrap ? 2 : 1); }

    int perfWidth() const { return pad * 2 + body.cap * 16; }

    int perfHeight() const { return pad * 2 + number.height + body.cap * 2 + pad / 2; }
};

void flight(Sheet &sheet, Box area, const Scale &size, const FlightdeckData &input) {
    const auto &small = size.label;
    const auto &body = size.body;
    const auto &num = size.number;
    auto content = sheet.inset(area, size.pad, size.pad);
    auto b = content.top(small.height + num.height);
    auto info = read(input);
    auto field = [&](int width, std::string_view label, std::string_view value,
                     uint32_t color = white) {
        auto slot = b.left(body.cap * width);
        sheet.write(slot.top(small.height), small, label, silver, centre);
        sheet.write(slot, num, value, color, centre);
    };
    Number n;
    if (input.aircraft && input.aircraft->boost > 0.) {
        auto &a = *input.aircraft;
        field(5, "MACH", n.format(a.speed / speedOfSound(a.location.z), false, 0, true), mint);
    } else {
        field(5, "TAS kt", n.format(info.knots));
    }
    field(7, "ALT ft", n.format(info.feet));
    field(7, "AGL ft", n.format(info.clearance), mint);
    field(5, "HDG", n.format(info.heading, false, 3, false, "°"));
    if (size.wrap) {
        b = sheet.inset(content, body.cap * 2, 0);
    }
    field(6, "BANK", n.format(info.bank, true, 0, false, "°"));
    field(5, "THR %", n.format(info.throttle));
    auto mode = b.left(body.cap * 6);
    sheet.write(mode.top(small.height), small, "MODE", silver, centre);
    sheet.write(mode, body, info.status.substr(0, 32), input.status.empty() ? mint : amber, centre);
    sheet.out.roll = info.roll;
    sheet.out.pitch = info.pitch;
    sheet.out.yaw = info.yaw;
    sheet.out.stickWidth = b.w;
    sheet.out.stickHeight = b.h;
    sheet.put(b, stick);
}

void performance(Sheet &sheet, Box area, const Scale &size, const Telemetry *perf) {
    auto b = sheet.inset(area, size.pad, size.pad);
    auto history = perf ? perf->history() : std::span<const float>{};
    double fps = history.empty() ? none : perf->fps();
    double ms = history.empty() ? none : perf->stats().p99;
    auto title = b.top(size.number.height);
    Number n;
    sheet.write(title.left(5 * size.body.cap), size.number, n.format(fps), mint);
    sheet.write(title.left(3 * size.body.cap), size.label, "FPS", silver);
    sheet.write(title.left(3 * size.body.cap), size.label, "P99", silver, right);
    sheet.write(title, size.label, n.format(ms, false, 0, true, " ms"), white, right);
    sheet.put(b.top(size.pad / 2));

    // Rate relative to the labelled frame budget. The midpoint is the
    // target. A bounded reciprocal scale avoids both clipping and jumps
    // when an isolated fast interval enters or leaves the window.
    static_assert(Telemetry::graph == 120);
    double budget = perf ? perf->budget() : Telemetry::defaultBudget;
    sheet.write(b.left(size.body.cap * 3), size.label, n.format(1000. / budget), silver);
    std::fill_n(sheet.out.samples, 32, 0);
    uint32_t i = Telemetry::graph - uint32_t(history.size());
    double prev = history.empty() ? 0. : history.front();
    for (double dt : history) {
        // A two-frame interval spans both frame slots. P99 remains raw.
        // Zero marks uncollected history. Keep a multi-second stall visible.
        auto y = std::max(1u, uint32_t(.5 + 255. * (budget / (budget + .5 * (dt + prev)))));
        prev = dt;
        sheet.out.samples[i / 4] |= y << (8 * (i % 4));
        ++i;
    }
    sheet.out.graphWidth = b.w;
    sheet.out.graphHeight = b.h;
    sheet.put(b, graph);
}
} // namespace

Instruments read(const FlightdeckData &input) {
    if (!input.aircraft) {
        return {none, none, none, none, none,
                none, 0,    0,    0,    input.status.empty() ? "--" : input.status};
    }
    const auto &a = *input.aircraft;
    const auto &act = a.actuators;
    auto axes = a.pose.axes();
    double heading = none, bank = none;
    if (axes.forward.x * axes.forward.x + axes.forward.y * axes.forward.y > 1e-12) {
        heading = std::round(deg(std::atan2(axes.forward.x, axes.forward.y)));
        if (heading < 0) {
            heading += 360;
        }
        bank = deg(std::atan2(-axes.right.z, axes.up.z));
    }
    auto status = input.status;
    if (status.empty()) {
        status = act.brake > .02   ? "Brake"
                 : a.boost > .0    ? "Boost"
                 : act.level       ? "Level"
                 : act.cruise      ? "Cruise"
                 : act.boost > .01 ? "Power"
                                   : "Glide";
    }
    return {a.speed * (3600. / 1852.),
            a.location.z / .3048,
            input.agl / .3048,
            heading,
            bank,
            (a.lever >= 0. ? a.lever : a.power) * 100.,
            channel(act.roll),
            channel(act.pitch),
            channel(act.yaw),
            status};
}

uint32_t layout(Packet &out, const Type &type, VkExtent2D size, const FlightdeckData &input,
                GuideCache *cache) {
    if ((input.menuSelection < 0 && !input.help && !input.performance && !input.telemetry &&
         !input.hints) ||
        size.width < 64 || size.height < 32 || size.width > 65535 || size.height > 65535) {
        return 0;
    }
    int w = int(size.width), h = int(size.height);
    if (input.menuSelection >= 0) {
        if (cache) {
            cache->pieces = 0;
        }
        Sheet sheet{out, type};
        auto cards = Flightdeck::menuCards(size);
        const int cardW = cards[0].w;
        const int x0 = cards[0].x;
        const auto &hero = type.atMost(std::clamp(h / 22, 16, 32));
        const auto &sub = type.atMost(std::clamp(h / 46, 10, 18));
        const auto &cardTitle = type.atMost(std::clamp(h / 34, 13, 22));
        const auto &cardBody = type.atMost(std::clamp(h / 54, 10, 15));
        const auto &cardMeta = type.atMost(std::clamp(h / 60, 9, 13));
        const int gap = std::max(10, cards[1].y - (cards[0].y + cards[0].h));
        const int headH = hero.height + sub.height + 10;
        const int headY = std::max(12, cards[0].y - headH - gap);
        if (headY + headH <= cards[0].y) {
            Box header{x0, headY, cardW, headH};
            sheet.write(header.top(hero.height), hero, "EXPLORAFLY3", white, left);
            sheet.put(header.top(6));
            sheet.write(header.top(sub.height), sub, "SELECT A MAP TO FLY", mint, left);
        }
        struct Entry {
            std::string_view key, title, line1, line2;
        };
        const Entry entries[2] = {
            {"1", "FJORDS & WORLD   ·   WESTLAND WYVERN S.4",
             "Norwegian fjords, Isle of Skye, Namib dunes, Utah canyons & Icelandic glaciers",
             "Free flight · Mach 3 boost (Shift) · F4 Meta Glasses · 12 air starts (Tab)"},
            {"2", "KERRVILLE AIRFIELD   ·   KERV RWY 12 (AA-5 TRAVELER)",
             "Follow the approach or press T to take control over Texas Hill Country",
             "Live F4 Glasses / Clean toggle · Pause & scrub (Space / Arrows) · Free look (RMB)"},
        };
        for (int i = 0; i < 2; ++i) {
            bool active = input.menuSelection == i;
            Box card{cards[i].x, cards[i].y, cards[i].w, cards[i].h};
            const int accentW = active ? 8 : 4;
            sheet.put(card.left(accentW), solid, active ? mint : rule);
            const int padX = std::clamp(card.w / 32, 12, 24);
            const int padY = std::clamp(card.h / 7, 10, 20);
            Box inner = sheet.inset(card, padX, padY);
            const int badgeW = cardTitle.width(" 1 ") + 10;
            Box titleRow = inner.top(cardTitle.height + 4);
            sheet.write(titleRow.left(badgeW), cardTitle, entries[i].key, active ? mint : silver,
                        centre);
            sheet.put(titleRow.left(8));
            sheet.write(titleRow, cardTitle, entries[i].title, active ? white : silver, left);
            const int spacer = std::max(4, std::min(10, (inner.h - cardBody.height - cardMeta.height) / 3));
            if (inner.h >= cardBody.height + spacer) {
                sheet.put(inner.top(spacer));
                sheet.write(inner.top(cardBody.height), cardBody, entries[i].line1,
                            active ? white : silver, left);
            }
            if (inner.h >= cardMeta.height + spacer) {
                sheet.put(inner.top(spacer));
                sheet.write(inner.top(cardMeta.height), cardMeta, entries[i].line2,
                            active ? mint : silver, left);
            }
            if (inner.h > 0) {
                sheet.put(inner);
            }
        }
        const int footY = cards[1].y + cards[1].h + gap;
        const int footH = sub.height + 10;
        if (footY + footH <= h - 8) {
            std::string_view footer =
                input.menuStatus.empty()
                    ? "Click a map or press 1 / 2   ·   Up / Down + Enter   ·   M switches maps anytime   ·   Esc Quit"
                    : input.menuStatus;
            sheet.write({x0, footY, cardW, footH}, sub, footer,
                        input.menuStatus.empty() ? silver : amber, centre);
        }
        return sheet.count <= int(std::size(out.pieces)) ? uint32_t(sheet.count) : 0;
    }
    int cap = std::clamp((h + 30) / 60, 10, maxBodyCap);
    int edge = std::min(cap, std::min(w, h) / 24);
    bool compact = w - 2 * edge < 460;
    Scale flightSize(type, std::min(cap, (w - 2 * edge) / (compact ? 26 : 46)), compact);
    Scale perfSize(type, std::min(cap, (w - 2 * edge) / 18));
    bool showFlight = input.telemetry && flightSize.flightWidth() + 2 * edge <= w &&
                      flightSize.flightHeight() + 2 * edge <= h;
    bool showPerf =
        input.performance && perfSize.perfWidth() + 2 * edge <= w &&
        perfSize.perfHeight() + 2 * edge + (showFlight ? flightSize.flightHeight() + edge : 0) <= h;
    Sheet sheet{out, type};
    auto resizeHint = [&]() {
        auto &font = type.atMost(10);
        std::string_view hint = "Enlarge window for controls";
        if (font.width(hint) + edge * 2 > w) {
            hint = "Resize window";
        }
        int width = font.width(hint) + edge * 2;
        if (width > w) {
            return 0u;
        }
        sheet.write({(w - width) / 2, (h - font.height) / 2, width, font.height}, font, hint, white,
                    centre);
        return uint32_t(sheet.count);
    };
    auto credit = input.credit.substr(0, sizeof(GuideCache::credit));
    const bool compactGuide = input.hints && !input.help;
    int mode = input.performance + 2 * input.telemetry + 4 * compactGuide + 8 * input.glasses +
               16 * input.azerty + 32 * int(input.traveler);
    if (cache && (input.help || compactGuide) && cache->pieces && cache->size.width == size.width &&
        cache->size.height == size.height && cache->mode == mode &&
        credit == std::string_view(cache->credit, cache->length)) {
        sheet.count = cache->pieces;
        showPerf = cache->performance;
        showFlight = cache->telemetry;
    } else if (cache) {
        cache->pieces = 0;
    }
    if (input.help && !sheet.count) {
        Box available{edge, edge, w - 2 * edge, h - 2 * edge};
        if (showPerf) {
            available.top(perfSize.perfHeight() + edge);
        }
        if (showFlight) {
            available.h -= flightSize.flightHeight() + edge;
        }
        Guide page;
        auto fit = [&](Box area) {
            for (int height = cap; height >= Type::sizes.front();) {
                page.size(type, height, false);
                if (page.boxWidth <= area.w && page.boxHeight <= area.h) {
                    return true;
                }
                if (page.boxWidth > area.w && page.boxHeight <= area.h) {
                    page.size(type, height, true);
                    if (page.boxWidth <= area.w && page.boxHeight <= area.h) {
                        return true;
                    }
                }
                height = page.body->cap - 1;
            }
            return false;
        };
        // At tiny sizes prioritise the controls. Avoid overdraw with the
        // live indicators and keep every invocation in bounds.
        if (!fit(available)) {
            showPerf = showFlight = false;
            available = {0, 0, w, h};
            if (!fit(available)) {
                return resizeHint();
            }
        }
        page.render(sheet, available, credit, input.glasses);
    }
    if (compactGuide && !sheet.count) {
        // Keep the entire corner clear of the centred instruments, even on a
        // narrow window. Glyph strips have no panel, padding or background.
        const auto &face = type.atMost(std::clamp((h + 54) / 108, 8, 14));
        std::string_view fjordsLines[] = {
            input.azerty ? "Z/S Pitch   Q/D Roll   A/E Yaw" : "W/S Pitch   A/D Roll   Q/E Yaw",
            "PgUp/Dn Throttle   Shift Boost   Space Brake",
            "G Glide   L Level   H Assist   R Reset   Tab Region",
            "C Cockpit / Chase   1-6 Mounts   Right click Look",
            "Wheel Zoom   Middle click Center   Hold N Cockpit Map",
            "P Pause   . Step   [ ] Time   F2 FPS   F3 Gauges",
            "F5 Photo   F6 Record   F7 Replay   F11 Full   V Sync",
            "M Menu   F8 Hide   F1 Help   Esc Quit"};
        std::string_view airfieldLines[] = {
            "AA-5 Traveler   ·   T Take control",
            "Space / P Pause   Left / Right Scrub   , / . Frame",
            "1-5 Approach points   [ / ] Speed   R Restart",
            "Right click Free Look   Wheel Zoom   Middle click Reset",
            "F2 FPS   F5 Photo   F11 Full   V Sync",
            "M Menu   F8 Hide   Esc Quit"};
        std::string_view controlLines[] = {
            input.traveler == TravelerMode::recovery ? "Impact   ·   Returning to flight"
            : input.traveler == TravelerMode::flaps  ? "AA-5   ·   In control   ·   F Raise flaps"
                                                    : "AA-5   ·   In control   ·   F Lower flaps",
            input.azerty ? "Z/S Pitch   Q/D Roll   A/E Yaw" : "W/S Pitch   A/D Roll   Q/E Yaw",
            "Shift/Ctrl Throttle   Space Brake   H Assist",
            "Right click Look   Wheel Zoom   Middle click Center",
            "P Pause   [ / ] Speed   R Replay   1-5 Approach points",
            "F2 FPS   F5 Photo   F11 Full   V Sync",
            "M Menu   F8 Hide   Esc Quit"};
        std::span<const std::string_view> lines = controlLines;
        if (input.traveler == TravelerMode::off) {
            lines = fjordsLines;
        }
        if (input.traveler == TravelerMode::approach) {
            lines = airfieldLines;
        }
        const auto &indicator = type.atMost(face.cap + 2);
        std::string_view state =
            input.glasses ? " GLASSES  ON   ·   F4 Toggle " : " GLASSES  OFF   ·   F4 Toggle ";
        int badge = indicator.width(state);
        int rightEdge = w - edge;
        int lineHeight = face.height + std::max(0, face.cap / 8);
        int y = h - edge - int(lines.size()) * lineHeight - indicator.height - 4;
        int width = badge;
        for (auto line : lines) {
            width = std::max(width, face.width(line));
        }
        if (showFlight && rightEdge - width < (w + flightSize.flightWidth()) / 2 + edge) {
            y -= flightSize.flightHeight() + edge;
        }
        const int room = edge + (showPerf ? perfSize.perfHeight() + edge : 0);
        if (rightEdge - width >= edge && y >= room) {
            for (auto line : lines) {
                int x = rightEdge - face.width(line);
                while (!line.empty()) {
                    auto g = face.next(line);
                    sheet.put({x, y, g.width, face.height}, hint, white, g.x, g.y);
                    x += g.width;
                }
                y += lineHeight;
            }
            sheet.write({rightEdge - badge, y + 4, badge, indicator.height}, indicator, state,
                        input.glasses ? mint : white);
        }
    }
    if (input.help || compactGuide) {
        if (cache && !cache->pieces) {
            cache->size = size;
            cache->mode = mode;
            cache->performance = showPerf;
            cache->telemetry = showFlight;
            cache->pieces = sheet.count;
            cache->length = credit.size();
            std::copy(credit.begin(), credit.end(), cache->credit);
        }
    }
    if (showPerf) {
        performance(
            sheet,
            {w - edge - perfSize.perfWidth(), edge, perfSize.perfWidth(), perfSize.perfHeight()},
            perfSize, input.timing);
    }
    if (showFlight) {
        flight(sheet,
               {(w - flightSize.flightWidth()) / 2, h - edge - flightSize.flightHeight(),
                flightSize.flightWidth(), flightSize.flightHeight()},
               flightSize, input);
    }
    if (!sheet.count) {
        return compactGuide ? 0u : resizeHint();
    }
    return sheet.count <= int(std::size(out.pieces)) ? uint32_t(sheet.count) : 0;
}
} // namespace fly::deck

namespace fly {
std::array<MenuBox, 2> Flightdeck::menuCards(VkExtent2D size) {
    int w = int(size.width), h = int(size.height);
    int margin = std::clamp(w / 14, 24, 96);
    int cardW = std::clamp(w - 2 * margin, 300, std::min(820, (w * 74) / 100));
    int cardH = std::clamp(h / 5, 92, 146);
    int gap = std::clamp(h / 32, 16, 28);
    int x0 = (w - cardW) / 2;
    int blockH = 2 * cardH + gap;
    int y0 = std::max(72, (h - blockH) / 2 + 12);
    return {MenuBox{x0, y0, cardW, cardH}, MenuBox{x0, y0 + cardH + gap, cardW, cardH}};
}
} // namespace fly
