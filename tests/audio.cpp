#include "audio.hpp"
#include <SDL2/SDL.h>
#include <cstdio>
#include <cstring>
using namespace fly;

int main() {
    // Force the dummy backend even if a workstation has speakers connected.
    if (SDL_setenv("SDL_AUDIODRIVER", "dummy", 1) || SDL_Init(0) != 0) {
        return 1;
    }
    for (int pass = 0; pass < 3; ++pass) {
        Audio output;
        output.update({});
        auto plant = pass == 2 ? Powerplant::traveler : Powerplant::wyvern;
        if (!output.open(plant) || !output.open(plant)) {
            std::fprintf(stderr, "Audio open failed: %s\n", SDL_GetError());
            return 2;
        }
        if (std::strcmp(SDL_GetCurrentAudioDriver(), "dummy") || output.rendered()) {
            return 3;
        }
        if (pass) {
            SoundState s{.rpm = 1200, .power = .8f, .speed = 100};
            for (int i = 0; i < 500 && output.rendered() < 2048; ++i) {
                s.power = float(i % 50) * .02f;
                s.volume = (i % 37 == 0) ? 0.f : 1.f;
                output.update(s);
                SDL_Delay(1);
            }
            std::printf("Audio · SDL2 dummy · %lu stereo frames at %d Hz\n",
                        (unsigned long)output.rendered(), Sound::rate);
            if (output.rendered() < 2048) {
                return 4;
            }
        }
    }
    if (SDL_WasInit(SDL_INIT_AUDIO)) {
        return 5;
    }
    SDL_Quit();
}
