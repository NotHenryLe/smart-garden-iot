#include <unity.h>

#include "fw_config.h"

void setUp() {}
void tearDown() {}

void test_firmware_identity() {
    TEST_ASSERT_EQUAL_STRING("1.1.0", FW_VERSION);
    TEST_ASSERT_EQUAL_STRING("garden-node-a", FW_TITLE);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_firmware_identity);
    return UNITY_END();
}
