#pragma once
#include "villages_data.hpp"

namespace fly::village {
// A small set of visual families, grouped from the Norwegian building type codes.
constexpr Use family(int type) {
    if (type >= 111 && type <= 159) {
        return Use::home;
    }
    if (type == 241 || type == 231 || type == 239) {
        return Use::barn;
    }
    if ((type >= 161 && type < 181) || (type >= 520 && type <= 539)) {
        return Use::cabin;
    }
    if (type == 183 || type == 245) {
        return Use::boat;
    }
    return Use::store;
}
} // namespace fly::village
