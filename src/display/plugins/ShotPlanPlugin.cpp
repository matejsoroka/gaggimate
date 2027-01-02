#include "ShotPlanPlugin.h"
#include <display/core/Controller.h>
#include <display/core/Event.h>
#include <display/plugins/BLEScalePlugin.h>

ShotPlanPlugin ShotPlanner;

void ShotPlanPlugin::setup(Controller *_controller, PluginManager *pluginManager) {
    controller = _controller;
    pluginManager->on("controller:volumetric-measurement:bluetooth:change",
                      [this](Event const &event) { measurement(event.getFloat("value")); });
    pluginManager->on("controller:mode:change", [this](Event const &) { close(); });
    pluginManager->on("profiles:profile:select", [this](Event const &) { close(); });
    pluginManager->on("controller:brew:start", [this](Event const &) { onBrewStart(); });
}

void ShotPlanPlugin::loop() {
    bool tare;
    String id;
    float newRatio;
    float newGrind;
    {
        std::lock_guard<std::mutex> lock(mutex);
        tare = tarePending;
        tarePending = false;
        id = saveProfileId;
        newRatio = saveRatio;
        saveProfileId = "";
        newGrind = saveGrind;
        saveGrind = 0;
    }
    if (tare)
        BLEScales.tare();
    if (!id.isEmpty()) {
        auto &settings = controller->getSettings();
        auto *profiles = controller->getProfileManager();
        const std::string stored =
            shotplan::storeRatio(settings.getShotPlanRatios().c_str(), id.c_str(), newRatio,
                                 [profiles](const std::string &other) { return profiles->profileExists(other.c_str()); });
        settings.setShotPlanRatios(stored.c_str());
    }
    const bool grindChanged = newGrind > 0 && newGrind != controller->getSettings().getShotPlanGrind();
    if (grindChanged)
        controller->getSettings().setShotPlanGrind(newGrind);
    if (!id.isEmpty() || grindChanged)
        controller->getSettings().save();
}

float ShotPlanPlugin::ratioFor(const String &id) const {
    const auto &settings = controller->getSettings();
    return shotplan::findRatio(settings.getShotPlanRatios().c_str(), id.c_str(), settings.getShotPlanRatio());
}

bool ShotPlanPlugin::open() {
    if (controller == nullptr || !controller->getSettings().isShotPlanActive() || controller->getMode() != MODE_BREW ||
        controller->isActive() || !controller->isReady() || controller->isManualSelected())
        return false;
    const Profile &profile = controller->getProfileManager()->getSelectedProfile();
    if (profile.utility || profile.phases.empty())
        return false;
    const float profileRatio = ratioFor(profile.id);
    const float lastGrind = shotplan::validGrind(controller->getSettings().getShotPlanGrind());
    std::lock_guard<std::mutex> lock(mutex);
    weigher.reset();
    profileId = profile.id;
    ratio = profileRatio;
    grind = lastGrind;
    dose = 0;
    out = 0;
    adjusted = false;
    tarePending = false;
    step = Step::WEIGH;
    return true;
}

void ShotPlanPlugin::close() {
    std::lock_guard<std::mutex> lock(mutex);
    step = Step::CLOSED;
    tarePending = false;
}

bool ShotPlanPlugin::isOpen() {
    std::lock_guard<std::mutex> lock(mutex);
    return step != Step::CLOSED;
}

void ShotPlanPlugin::measurement(float weight) {
    bool moved = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (step != Step::WEIGH) // the plan is fixed: by then the espresso cup goes on the scale
            return;
        if (weigher.sample(weight, millis()))
            tarePending = true;
        if (std::abs(weight - activityWeight) > 1.0f) {
            activityWeight = weight;
            moved = true;
        }
    }
    if (moved)
        controller->updateLastAction(); // no standby while coffee is being weighed
}

void ShotPlanPlugin::zero() {
    controller->updateLastAction();
    std::lock_guard<std::mutex> lock(mutex);
    if (step != Step::WEIGH)
        return;
    weigher.zero(millis());
    tarePending = true;
}

void ShotPlanPlugin::next() {
    controller->updateLastAction();
    std::lock_guard<std::mutex> lock(mutex);
    if (step != Step::WEIGH || weigher.dose() <= 0)
        return;
    if (dose != weigher.dose()) { // coming back without reweighing keeps the adjusted weight
        dose = weigher.dose();
        out = shotplan::suggestOut(dose, ratio);
    }
    step = Step::PLAN;
}

void ShotPlanPlugin::back() {
    controller->updateLastAction();
    std::lock_guard<std::mutex> lock(mutex);
    if (step == Step::PLAN)
        step = Step::WEIGH;
}

void ShotPlanPlugin::adjust(int grams) {
    controller->updateLastAction();
    std::lock_guard<std::mutex> lock(mutex);
    if (step != Step::PLAN)
        return;
    out = shotplan::adjustOut(dose, out, grams);
    ratio = out / dose; // a reweighed dose keeps the chosen ratio
    adjusted = true;
}

void ShotPlanPlugin::adjustGrind(int steps) {
    controller->updateLastAction();
    std::lock_guard<std::mutex> lock(mutex);
    if (step == Step::PLAN)
        grind = shotplan::adjustGrind(grind, steps);
}

ShotPlanPlugin::View ShotPlanPlugin::view() {
    View result;
    if (controller == nullptr)
        return result;
    const bool healthy = controller->isBluetoothScaleHealthy();
    const uint32_t now = millis();
    std::lock_guard<std::mutex> lock(mutex);
    result.step = step;
    result.connected = healthy;
    result.weigh = weigher.getStep();
    result.lifted = weigher.lifted(now);
    result.tooMuch = weigher.tooMuch(now);
    result.weight = weigher.fresh(now) ? weigher.weight() : 0;
    result.dose = step == Step::PLAN ? dose : weigher.dose();
    result.out = out;
    result.grind = grind;
    return result;
}

bool ShotPlanPlugin::apply(Profile &profile) {
    std::lock_guard<std::mutex> lock(mutex);
    if (step == Step::CLOSED || profile.id != profileId)
        return false;
    // The brew switch can start the shot before the plan was opened: then the weighed dose gets its suggested weight.
    const bool planned = step == Step::PLAN;
    const float shotDose = planned ? dose : weigher.dose();
    if (shotDose <= 0)
        return false;
    profile.applyShotPlan(shotDose, planned ? out : shotplan::suggestOut(shotDose, ratio));
    profile.grind = planned ? grind : 0; // only a setting the user has seen goes into the history
    return true;
}

void ShotPlanPlugin::onBrewStart() {
    std::lock_guard<std::mutex> lock(mutex);
    if (step == Step::PLAN && adjusted) {
        saveProfileId = profileId;
        saveRatio = ratio;
    }
    if (step == Step::PLAN)
        saveGrind = grind;
    step = Step::CLOSED;
    tarePending = false;
}
