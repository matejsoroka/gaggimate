#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <display/plugins/SmartDoseCoordinator.h> // Reading, validDose
#include <functional>
#include <string>

// Pure logic of the weigh -> plan -> brew flow (no Arduino dependencies, see test/test_shot_plan).
namespace shotplan {
static constexpr float MAX_DOSE_G = 40.0f;  // matches smartdose::validDose: anything heavier is not coffee
static constexpr float EMPTY_TARE_G = 0.5f; // the scale shows about zero after a tare
static constexpr float LIFTED_G = -2.0f;    // below this the tared cup is off the scale
static constexpr float CUP_MIN_G = 2.0f;    // lightest thing that Zero counts as a cup
static constexpr float SAME_CUP_G = 0.5f;   // a cup weighed twice
static constexpr uint32_t TARE_TIMEOUT_MS = 5000;
static constexpr float MIN_RATIO = 1.0f;
static constexpr float MAX_RATIO = 5.0f;
static constexpr float DEFAULT_RATIO = 2.0f;
static constexpr float MIN_GRIND = 1.0f; // numbers on the grinder's dial
static constexpr float MAX_GRIND = 5.0f;
static constexpr float FIRST_GRIND = 3.0f; // where the first tap starts
static constexpr float GRIND_STEP = 0.25f;

inline float round1(float v) { return std::round(v * 10.0f) / 10.0f; }
inline float clampRatio(float ratio) {
    return std::isfinite(ratio) && ratio > 0.0f ? std::min(std::max(ratio, MIN_RATIO), MAX_RATIO) : DEFAULT_RATIO;
}

// Weighs the coffee in a cup whose own weight is unknown. A steady reading above the largest dose can only be the cup, so it
// is tared, once: after that the same reading means too much coffee. Lighter cups need Zero.
class DoseWeigher {
  public:
    enum class Step { CUP, TARING, COFFEE };

    void reset() { *this = DoseWeigher(); }

    // Returns true when the scale has to be tared now.
    bool sample(float value, uint32_t now) {
        if (!std::isfinite(value)) {
            reading = smartdose::Reading{};
            return false;
        }
        reading.update(value, now);
        if (step == Step::TARING) {
            // Coffee can already be on its way in, or the cup lifted, before a reading near zero arrives.
            if (std::abs(value) <= EMPTY_TARE_G || (cupTared && value < tareWeight / 2)) {
                step = cupTared ? Step::COFFEE : Step::CUP;
                reading.stableSince = now;
            } else if (now - tareStarted > TARE_TIMEOUT_MS) {
                step = Step::CUP; // the tare got lost, or the cup was lifted meanwhile
                cupTared = false;
            }
            return false;
        }
        if (!reading.stable(now) || value < LIFTED_G)
            return false; // lifting the cup keeps the last steady dose
        if (value > MAX_DOSE_G) {
            doseGrams = 0;
            if (cupTared && std::abs(value - tareWeight) > SAME_CUP_G)
                return false; // otherwise it is the cup again: it was off the scale when the tare arrived
            startTare(now, true);
            return true;
        }
        doseGrams = smartdose::validDose(value) ? round1(value) : 0;
        return false;
    }

    // The user zeroes the scale; the caller tares it.
    void zero(uint32_t now) { startTare(now, reading.fresh(now) && reading.weight > CUP_MIN_G); }

    Step getStep() const { return step; }
    float dose() const { return step == Step::TARING ? 0 : doseGrams; } // 0 = no steady dose
    float weight() const { return reading.weight; }
    bool fresh(uint32_t now) const { return reading.fresh(now); }
    bool lifted(uint32_t now) const { return fresh(now) && reading.weight < LIFTED_G; }
    bool tooMuch(uint32_t now) const { return cupTared && step != Step::TARING && fresh(now) && reading.weight > MAX_DOSE_G; }

  private:
    void startTare(uint32_t now, bool withCup) {
        tareWeight = reading.weight;
        step = Step::TARING;
        cupTared = withCup;
        tareStarted = now;
        doseGrams = 0;
    }

    smartdose::Reading reading;
    Step step = Step::CUP;
    bool cupTared = false;
    uint32_t tareStarted = 0;
    float tareWeight = 0; // shown just before the tare
    float doseGrams = 0;
};

inline float suggestOut(float dose, float ratio) { return round1(dose * clampRatio(ratio)); }

inline float adjustOut(float dose, float out, int grams) {
    return round1(std::min(std::max(out + static_cast<float>(grams), dose * MIN_RATIO), dose * MAX_RATIO));
}

// The dial number the user set on the grinder; 0 = never told.
inline float validGrind(float grind) { return grind >= MIN_GRIND && grind <= MAX_GRIND ? grind : 0.0f; }

inline float adjustGrind(float grind, int steps) {
    if (validGrind(grind) <= 0)
        return FIRST_GRIND;
    return std::min(std::max(grind + static_cast<float>(steps) * GRIND_STEP, MIN_GRIND), MAX_GRIND);
}

// "2.75", "2.5", "3"; empty when unknown.
inline std::string grindText(float grind) {
    if (validGrind(grind) <= 0)
        return "";
    char text[16];
    snprintf(text, sizeof(text), "%.2f", grind);
    std::string result = text;
    while (result.back() == '0')
        result.pop_back();
    if (result.back() == '.')
        result.pop_back();
    return result;
}

// Remembered ratios, stored as "profileId=2.10,otherId=1.90".
inline float findRatio(const std::string &stored, const std::string &id, float fallback) {
    size_t start = 0;
    while (start < stored.size()) {
        const size_t end = std::min(stored.find(',', start), stored.size());
        const size_t eq = stored.find('=', start);
        if (eq < end && stored.compare(start, eq - start, id) == 0)
            return clampRatio(strtof(stored.c_str() + eq + 1, nullptr));
        start = end + 1;
    }
    return clampRatio(fallback);
}

// Sets the ratio of one profile and drops the entries `exists` does not know any more.
inline std::string storeRatio(const std::string &stored, const std::string &id, float ratio,
                              const std::function<bool(const std::string &)> &exists) {
    char value[16];
    snprintf(value, sizeof(value), "%.3f", clampRatio(ratio));
    std::string result = id + "=" + value;
    size_t start = 0;
    while (start < stored.size()) {
        const size_t end = std::min(stored.find(',', start), stored.size());
        const size_t eq = stored.find('=', start);
        if (eq < end) {
            const std::string other = stored.substr(start, eq - start);
            if (other != id && exists(other))
                result += "," + stored.substr(start, end - start);
        }
        start = end + 1;
    }
    return result;
}
} // namespace shotplan
