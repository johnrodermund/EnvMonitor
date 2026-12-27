#include <unity.h>
#include "reset_reason.h"

void setUp() {}
void tearDown() {}

//Numbers are ESP-IDF's esp_reset_reason_t; the sketch checks at compile time that they still match
void names_each_reason() {
  TEST_ASSERT_EQUAL_STRING("poweron", resetReasonName(1));
  TEST_ASSERT_EQUAL_STRING("external", resetReasonName(2));
  TEST_ASSERT_EQUAL_STRING("software", resetReasonName(3));
  TEST_ASSERT_EQUAL_STRING("panic", resetReasonName(4));
  TEST_ASSERT_EQUAL_STRING("int_wdt", resetReasonName(5));
  TEST_ASSERT_EQUAL_STRING("task_wdt", resetReasonName(6));
  TEST_ASSERT_EQUAL_STRING("wdt", resetReasonName(7));
  TEST_ASSERT_EQUAL_STRING("deepsleep", resetReasonName(8));
  TEST_ASSERT_EQUAL_STRING("brownout", resetReasonName(9));
}

void anything_else_is_unknown() {
  TEST_ASSERT_EQUAL_STRING("unknown", resetReasonName(0));
  TEST_ASSERT_EQUAL_STRING("unknown", resetReasonName(10));
  TEST_ASSERT_EQUAL_STRING("unknown", resetReasonName(-1));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(names_each_reason);
  RUN_TEST(anything_else_is_unknown);
  return UNITY_END();
}
