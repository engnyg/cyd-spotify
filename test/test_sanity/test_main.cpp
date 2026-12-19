#include <unity.h>

void setUp() {}
void tearDown() {}

static void test_arithmetic() { TEST_ASSERT_EQUAL(2, 1 + 1); }

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_arithmetic);
  return UNITY_END();
}
