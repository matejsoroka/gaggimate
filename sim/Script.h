#pragma once
#include "SdlDriver.h"
#include <SDL.h>
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

// Timed input for the simulator: `--script "3000 tap 240 240; 4000 key 4; 5000 shot out.bmp; 6000 quit"`.
// Times are ms since start. `down`/`up` hold a press; keys are the simulator's own.
// `weight <grams> [seconds]` loads the simulated scale, e.g. to let espresso run into the cup.
class SimScript {
  public:
    void load(const char *text) {
        std::stringstream all(text);
        std::string part;
        while (std::getline(all, part, ';')) {
            std::stringstream in(part);
            Step step;
            if (!(in >> step.at >> step.action))
                continue;
            in >> step.a >> step.b;
            if (step.action == "tap") { // a press long enough for LVGL to poll it, short enough for a click
                steps.push_back({step.at, "down", step.a, step.b});
                steps.push_back({step.at + 120, "up", step.a, step.b});
            } else {
                steps.push_back(step);
            }
        }
    }

    void run(unsigned long now, SdlDriver &driver) {
        for (auto &step : steps) {
            if (step.done || now < step.at)
                continue;
            step.done = true;
            SDL_Event e = {};
            if (step.action == "down" || step.action == "up") {
                e.type = step.action == "down" ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                e.button.button = SDL_BUTTON_LEFT;
                e.button.x = atoi(step.a.c_str());
                e.button.y = atoi(step.b.c_str());
                SDL_PushEvent(&e);
            } else if (step.action == "key" || step.action == "keyup") {
                e.type = step.action == "key" ? SDL_KEYDOWN : SDL_KEYUP;
                e.key.keysym.sym = step.a[0];
                SDL_PushEvent(&e);
            } else if (step.action == "weight") { // on the scale, reached over b seconds
                rampFrom = std::max(g_simScaleTarget, 0.0f);
                rampTo = atof(step.a.c_str());
                rampStart = now;
                rampMs = atof(step.b.c_str()) * 1000.0f;
                ramping = true;
            } else if (step.action == "shot") {
                driver.screenshot(step.a.c_str());
            } else if (step.action == "quit") {
                e.type = SDL_QUIT;
                SDL_PushEvent(&e);
            }
        }
        if (ramping) {
            const float done = rampMs > 0.0f ? std::min((now - rampStart) / rampMs, 1.0f) : 1.0f;
            g_simScaleTarget = rampFrom + (rampTo - rampFrom) * done;
            ramping = done < 1.0f;
        }
    }

  private:
    struct Step {
        unsigned long at = 0;
        std::string action, a, b;
        bool done = false;
    };
    std::vector<Step> steps;
    bool ramping = false;
    float rampFrom = 0.0f;
    float rampTo = 0.0f;
    float rampMs = 0.0f;
    unsigned long rampStart = 0;
};
