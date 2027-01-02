// Unit tests: weighing the dose in an unknown cup, and planning the shot from it.
// Host-side, no ESP32/Arduino runtime — pio test -e native -f test_shot_plan.

#include <unity.h>

#include "display/core/ShotPlan.h"

using namespace shotplan;
using Step = DoseWeigher::Step;

// A scale with a tare, sampled every 100 ms like the real one.
struct Rig {
    DoseWeigher weigher;
    uint32_t now = 1000;
    float load = 0;
    float offset = 0;
    int tares = 0;
    bool tareWorks = true;

    void put(float grams, uint32_t ms = 1500) {
        load = grams;
        run(ms);
    }
    void run(uint32_t ms, float noise = 0) {
        for (uint32_t t = 0; t < ms; t += 100) {
            now += 100;
            noise = -noise;
            if (weigher.sample(load - offset + noise, now)) {
                tares++;
                if (tareWorks)
                    offset = load;
            }
        }
    }
    void zero() {
        weigher.zero(now);
        offset = load;
        run(1000);
    }
};

static constexpr float CUP = 62.4f;

void setUp() {}
void tearDown() {}

void test_cup_is_tared_once_and_coffee_weighed() {
    Rig rig;
    rig.run(1000);
    TEST_ASSERT_EQUAL(0, rig.tares);
    rig.put(CUP);
    TEST_ASSERT_EQUAL(1, rig.tares);
    TEST_ASSERT_TRUE(rig.weigher.getStep() == Step::COFFEE);
    TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
    rig.put(CUP + 18.23f);
    TEST_ASSERT_EQUAL_FLOAT(18.2f, rig.weigher.dose());
    TEST_ASSERT_EQUAL(1, rig.tares);
}

void test_cup_filled_away_from_the_scale() {
    Rig rig;
    rig.put(CUP);
    rig.put(0);
    TEST_ASSERT_TRUE(rig.weigher.lifted(rig.now));
    TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
    rig.put(CUP + 18.0f);
    TEST_ASSERT_EQUAL_FLOAT(18.0f, rig.weigher.dose());
    rig.put(0, 5000); // taken off to fill the portafilter
    TEST_ASSERT_EQUAL_FLOAT(18.0f, rig.weigher.dose());
    TEST_ASSERT_EQUAL(1, rig.tares);
}

void test_cup_already_zeroed_on_the_scale() {
    Rig rig;
    rig.load = CUP;
    rig.offset = CUP;
    rig.run(1000);
    rig.put(CUP + 17.5f);
    TEST_ASSERT_EQUAL_FLOAT(17.5f, rig.weigher.dose());
    TEST_ASSERT_EQUAL(0, rig.tares);
}

void test_light_cup_needs_zero() {
    Rig rig;
    rig.put(25);
    TEST_ASSERT_EQUAL(0, rig.tares);
    rig.zero();
    TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
    rig.put(25 + 18);
    TEST_ASSERT_EQUAL_FLOAT(18, rig.weigher.dose());
}

void test_zero_with_an_empty_scale_still_expects_a_cup() {
    Rig rig;
    rig.run(1000);
    rig.zero();
    rig.put(CUP);
    TEST_ASSERT_EQUAL(1, rig.tares);
    rig.put(CUP + 18);
    TEST_ASSERT_EQUAL_FLOAT(18, rig.weigher.dose());
}

void test_overfilled_cup_is_not_tared_away() {
    Rig rig;
    rig.put(CUP);
    rig.put(CUP + 45);
    TEST_ASSERT_EQUAL(1, rig.tares);
    TEST_ASSERT_TRUE(rig.weigher.tooMuch(rig.now));
    TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
    rig.put(CUP + 19);
    TEST_ASSERT_FALSE(rig.weigher.tooMuch(rig.now));
    TEST_ASSERT_EQUAL_FLOAT(19, rig.weigher.dose());
}

void test_removed_coffee_clears_the_dose() {
    Rig rig;
    rig.put(CUP);
    rig.put(CUP + 18);
    rig.put(CUP);
    TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
    rig.put(CUP + 3);
    TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
}

void test_coffee_added_while_zeroing() {
    Rig rig;
    rig.load = CUP;
    while (rig.tares == 0)
        rig.run(100);
    rig.load = CUP + 6; // no reading near zero is ever seen
    rig.run(100);
    rig.put(CUP + 18.2f);
    TEST_ASSERT_EQUAL_FLOAT(18.2f, rig.weigher.dose());
    TEST_ASSERT_EQUAL(1, rig.tares);
}

void test_cup_lifted_before_the_tare_arrived() {
    Rig rig;
    rig.tareWorks = false;
    rig.put(CUP);
    rig.tareWorks = true;
    rig.put(0); // the scale zeroed itself empty
    rig.put(CUP);
    TEST_ASSERT_EQUAL(2, rig.tares);
    rig.put(CUP + 18);
    TEST_ASSERT_EQUAL_FLOAT(18, rig.weigher.dose());
}

void test_lost_tare_is_retried() {
    Rig rig;
    rig.tareWorks = false;
    rig.put(CUP, 4000);
    TEST_ASSERT_EQUAL(1, rig.tares);
    TEST_ASSERT_TRUE(rig.weigher.getStep() == Step::TARING);
    rig.tareWorks = true;
    rig.run(4000);
    TEST_ASSERT_EQUAL(2, rig.tares);
    TEST_ASSERT_TRUE(rig.weigher.getStep() == Step::COFFEE);
}

void test_noise_and_dropouts() {
    Rig rig;
    rig.put(CUP);
    rig.load = CUP + 18;
    rig.run(2000, 0.05f);
    TEST_ASSERT_FLOAT_WITHIN(0.11f, 18, rig.weigher.dose());
    rig.weigher.sample(NAN, rig.now);
    TEST_ASSERT_FALSE(rig.weigher.fresh(rig.now));
    TEST_ASSERT_FLOAT_WITHIN(0.11f, 18, rig.weigher.dose());
    rig.now += 10000;
    rig.weigher.sample(55, rig.now); // one reading after a gap is not steady
    TEST_ASSERT_EQUAL(1, rig.tares);
}

void test_pouring_never_counts_as_steady() {
    Rig rig;
    rig.put(CUP);
    for (float g = 0; g < 18; g += 0.5f) {
        rig.put(CUP + g, 100);
        TEST_ASSERT_EQUAL_FLOAT(0, rig.weigher.dose());
    }
}

void test_plan_ratio_and_limits() {
    TEST_ASSERT_EQUAL_FLOAT(36.4f, suggestOut(18.2f, 2));
    TEST_ASSERT_EQUAL_FLOAT(36, suggestOut(18, NAN));
    TEST_ASSERT_EQUAL_FLOAT(90, suggestOut(18, 99));
    TEST_ASSERT_EQUAL_FLOAT(37.4f, adjustOut(18.2f, 36.4f, 1));
    TEST_ASSERT_EQUAL_FLOAT(35.4f, adjustOut(18.2f, 36.4f, -1));
    TEST_ASSERT_EQUAL_FLOAT(18.2f, adjustOut(18.2f, 18.5f, -1));
    TEST_ASSERT_EQUAL_FLOAT(91, adjustOut(18.2f, 90.5f, 1));
}

void test_ratios_are_remembered_per_profile() {
    const auto all = [](const std::string &) { return true; };
    std::string stored;
    TEST_ASSERT_EQUAL_FLOAT(2, findRatio(stored, "a", 2));
    stored = storeRatio(stored, "a", 2.1f, all);
    stored = storeRatio(stored, "ab", 1.8f, all);
    stored = storeRatio(stored, "a", 2.5f, all);
    TEST_ASSERT_EQUAL_FLOAT(2.5f, findRatio(stored, "a", 2));
    TEST_ASSERT_EQUAL_FLOAT(1.8f, findRatio(stored, "ab", 2));
    TEST_ASSERT_EQUAL_FLOAT(2, findRatio(stored, "b", 2));
    stored = storeRatio(stored, "c", 3, [](const std::string &id) { return id == "a"; });
    TEST_ASSERT_EQUAL_STRING("c=3.000,a=2.500", stored.c_str());
    TEST_ASSERT_EQUAL_FLOAT(2, findRatio("garbage,,=,x", "a", 2));
    // The remembered ratio gives back the weight the user chose.
    TEST_ASSERT_EQUAL_FLOAT(39.4f, suggestOut(18.2f, findRatio(storeRatio("", "a", 39.4f / 18.2f, all), "a", 2)));
}

void test_grinder_setting() {
    TEST_ASSERT_EQUAL_STRING("", grindText(0).c_str());
    TEST_ASSERT_EQUAL_FLOAT(3, adjustGrind(0, -1)); // the first tap only makes it known
    TEST_ASSERT_EQUAL_STRING("3", grindText(3).c_str());
    TEST_ASSERT_EQUAL_STRING("2.75", grindText(adjustGrind(3, -1)).c_str());
    TEST_ASSERT_EQUAL_STRING("2.5", grindText(adjustGrind(2.75f, -1)).c_str());
    TEST_ASSERT_EQUAL_FLOAT(1, adjustGrind(1, -1));
    TEST_ASSERT_EQUAL_FLOAT(5, adjustGrind(5, 1));
    TEST_ASSERT_EQUAL_FLOAT(0, validGrind(NAN));
    TEST_ASSERT_EQUAL_FLOAT(0, validGrind(7));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_cup_is_tared_once_and_coffee_weighed);
    RUN_TEST(test_cup_filled_away_from_the_scale);
    RUN_TEST(test_cup_already_zeroed_on_the_scale);
    RUN_TEST(test_light_cup_needs_zero);
    RUN_TEST(test_zero_with_an_empty_scale_still_expects_a_cup);
    RUN_TEST(test_overfilled_cup_is_not_tared_away);
    RUN_TEST(test_removed_coffee_clears_the_dose);
    RUN_TEST(test_coffee_added_while_zeroing);
    RUN_TEST(test_cup_lifted_before_the_tare_arrived);
    RUN_TEST(test_lost_tare_is_retried);
    RUN_TEST(test_noise_and_dropouts);
    RUN_TEST(test_pouring_never_counts_as_steady);
    RUN_TEST(test_plan_ratio_and_limits);
    RUN_TEST(test_ratios_are_remembered_per_profile);
    RUN_TEST(test_grinder_setting);
    return UNITY_END();
}
