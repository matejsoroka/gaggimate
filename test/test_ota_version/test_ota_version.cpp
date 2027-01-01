// Unit tests: which release counts as an update.
// Host-side, no ESP32/Arduino runtime — pio test -e native -f test_ota_version.

#include <string>
#include <unity.h>

// The little of Arduino's String that semver_extensions.cpp uses.
struct String : std::string {
    String(const char *s) : std::string(s) {}
    String(const std::string &s) : std::string(s) {}
    String(int value) : std::string(std::to_string(value)) {}
};

#include <semver_extensions.cpp>

static bool newer(const char *candidate, const char *installed) {
    semver_t a = from_string(candidate);
    semver_t b = from_string(installed);
    const bool result = a > b;
    semver_free(&a);
    semver_free(&b);
    return result;
}

void setUp() {}
void tearDown() {}

void test_plain_versions() {
    TEST_ASSERT_TRUE(newer("1.10.1", "1.10.0"));
    TEST_ASSERT_TRUE(newer("1.10.0", "1.9.9"));
    TEST_ASSERT_FALSE(newer("1.10.0", "1.10.0"));
    TEST_ASSERT_FALSE(newer("1.9.0", "1.10.0"));
}

void test_numbered_custom_releases() {
    TEST_ASSERT_TRUE(newer("1.10.1-custom.2", "1.10.1-custom.1"));
    TEST_ASSERT_TRUE(newer("1.10.1-custom.10", "1.10.1-custom.9"));
    TEST_ASSERT_FALSE(newer("1.10.1-custom.1", "1.10.1-custom.2"));
    TEST_ASSERT_FALSE(newer("1.10.1-custom.2", "1.10.1-custom.2"));
    TEST_ASSERT_TRUE(newer("1.10.1-custom.1", "1.10.0"));
    TEST_ASSERT_TRUE(newer("1.10.2", "1.10.1-custom.9"));
}

void test_releases_reach_installs_that_cut_the_version_at_the_dot() {
    // custom.1 and custom.2 see only "custom" in their own version and in the release's.
    TEST_ASSERT_TRUE(newer("1.10.1-custom3", "1.10.1-custom"));
    TEST_ASSERT_TRUE(newer("1.10.1-custom4", "1.10.1-custom3"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_plain_versions);
    RUN_TEST(test_numbered_custom_releases);
    RUN_TEST(test_releases_reach_installs_that_cut_the_version_at_the_dot);
    return UNITY_END();
}
