#ifndef SHOTPLANPLUGIN_H
#define SHOTPLANPLUGIN_H

#include <Arduino.h>
#include <display/core/Plugin.h>
#include <display/core/ShotPlan.h>
#include <mutex>

struct Profile;

// Weigh -> plan -> brew: Start on the display first weighs the coffee, then shows dose and target weight for adjustment.
// Controller::activate() applies an open plan to its copy of the profile, whichever button starts the shot.
class ShotPlanPlugin : public Plugin {
  public:
    enum class Step { CLOSED, WEIGH, PLAN };
    struct View {
        Step step = Step::CLOSED;
        shotplan::DoseWeigher::Step weigh = shotplan::DoseWeigher::Step::CUP;
        bool connected = false;
        bool lifted = false;
        bool tooMuch = false;
        float weight = 0;
        float dose = 0; // 0 = no steady dose yet
        float out = 0;
        float grind = 0; // 0 = not set yet
    };

    void setup(Controller *controller, PluginManager *pluginManager) override;
    void loop() override;

    bool open(); // false when this shot does not use the flow
    void close();
    bool isOpen();
    void zero();
    void next();
    void back();
    void adjust(int grams);
    void adjustGrind(int steps);
    View view();
    bool apply(Profile &profile); // false when there is no weighed dose

  private:
    void measurement(float weight);
    void onBrewStart();
    float ratioFor(const String &profileId) const;

    Controller *controller = nullptr;
    // Never held while calling into the controller's process or the scale (GM-325).
    std::mutex mutex;
    Step step = Step::CLOSED;
    shotplan::DoseWeigher weigher;
    String profileId;
    float ratio = shotplan::DEFAULT_RATIO;
    float dose = 0;
    float out = 0;
    float grind = 0;
    bool adjusted = false;
    bool tarePending = false;
    float activityWeight = 0;
    String saveProfileId; // ratio to remember, written by loop()
    float saveRatio = 0;
    float saveGrind = 0; // grinder setting to remember, 0 = nothing new
};

extern ShotPlanPlugin ShotPlanner;

#endif // SHOTPLANPLUGIN_H
