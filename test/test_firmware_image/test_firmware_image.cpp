// Unit tests: the uploaded firmware image is recognised, and images for the other boards are refused.
// Host-side, no ESP32/Arduino runtime — pio test -e native -f test_firmware_image.

#include <unity.h>

#include <string>

#include "display/plugins/FirmwareImageCheck.h"

static constexpr char SCREEN[] = "display-firmware.bin";
static constexpr char HEADLESS[] = "display-headless-firmware.bin";

static bool accepts(const char *marker, const std::string &image, size_t chunk) {
    FirmwareImageCheck check(marker);
    for (size_t i = 0; i < image.size(); i += chunk) {
        const std::string part = image.substr(i, chunk);
        check.feed(reinterpret_cast<const uint8_t *>(part.data()), part.size());
    }
    TEST_ASSERT_EQUAL(image.size(), check.size());
    return check.isThisBuild();
}

static std::string image(const std::string &content) { return "\xE9" + std::string(100, 'x') + content + std::string(100, 'y'); }

void setUp() {}
void tearDown() {}

void test_own_build_is_accepted_for_every_chunk_size() {
    for (size_t chunk = 1; chunk <= 230; chunk++) {
        TEST_ASSERT_TRUE(accepts(SCREEN, image(SCREEN), chunk));
        TEST_ASSERT_TRUE(accepts(HEADLESS, image(HEADLESS), chunk));
    }
}

void test_other_builds_are_refused() {
    TEST_ASSERT_FALSE(accepts(SCREEN, image(HEADLESS), 64));
    TEST_ASSERT_FALSE(accepts(HEADLESS, image(SCREEN), 64));
    TEST_ASSERT_FALSE(accepts(SCREEN, image("board-firmware.bin"), 64));
}

void test_match_restarts_after_a_partial_one() {
    TEST_ASSERT_TRUE(accepts(SCREEN, image("display-firmdisplay-firmware.bin"), 7));
    TEST_ASSERT_TRUE(accepts(SCREEN, image("ddisplay-firmware.bin"), 7));
}

void test_missing_magic_is_refused() {
    TEST_ASSERT_FALSE(accepts(SCREEN, std::string("PK") + SCREEN, 64));
    TEST_ASSERT_FALSE(accepts(SCREEN, "", 64));
}

void test_truncated_marker_and_reset() {
    FirmwareImageCheck check(SCREEN);
    const std::string good = image(SCREEN);
    check.feed(reinterpret_cast<const uint8_t *>(good.data()), good.size());
    TEST_ASSERT_TRUE(check.isThisBuild());
    check.reset();
    TEST_ASSERT_FALSE(check.isThisBuild());
    TEST_ASSERT_FALSE(accepts(SCREEN,
                              "\xE9"
                              "display-firmware.bi",
                              64));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_own_build_is_accepted_for_every_chunk_size);
    RUN_TEST(test_other_builds_are_refused);
    RUN_TEST(test_match_restarts_after_a_partial_one);
    RUN_TEST(test_missing_magic_is_refused);
    RUN_TEST(test_truncated_marker_and_reset);
    return UNITY_END();
}
