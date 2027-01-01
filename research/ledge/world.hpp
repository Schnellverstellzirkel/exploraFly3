#pragma once
#include "contact.cliff.ray.hpp"
#include "resident_lakes.hpp"
#include "survey.hpp"
#include <memory>
#include <stdexcept>
#include <vector>

namespace fly::ledge {
inline Survey vegetation(const Terrain &field) {
    Survey cover;
    cover.read(field);
    if (!cover.cells[unsigned(Region::olden)].empty()) {
        cover.observed = readCrowns();
    }
    return cover;
}

struct World {
    Terrain field;
    ContactLakes guard;
    joint::Charts charts;

    // Exposure stores a pointer to this instance's joint charts.
    World(const World &) = delete;
    World &operator=(const World &) = delete;

    explicit World(const char *map, bool exposed = true) {
        field.load({&map, 1}, 1);
        std::vector<Lake> lakes;
        resident::Runs runs;
        runs.find(field, lakes);
        guard.assign(field, runs.spans);
        auto p = std::make_shared<joint::Exposure>();
        p->charts = &charts;
        if (exposed) {
            auto cover = vegetation(field);
            if (!p->build(field, &cover, &guard)) {
                throw std::runtime_error("Missing cliff survey");
            }
        } else {
            p->gain = {};
        }
        guard.cliffs = std::move(p);
    }
};
} // namespace fly::ledge
