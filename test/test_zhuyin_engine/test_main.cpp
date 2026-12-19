#include <unity.h>

#include <string>

#include "dict.h"
#include "engine.h"
#include "mini_dict.h"

using namespace zy;

static Dict dict;

void setUp() { TEST_ASSERT_TRUE(dict.load(mini_dict_blob, mini_dict_blob_len)); }
void tearDown() {}

static void type(Engine& e, const char32_t* symbols) {
  for (const char32_t* p = symbols; *p; ++p) {
    if (*p == U' ') e.pressSpace();
    else e.pressSymbol(*p);
  }
}

static void test_phrase_first() {
  Engine e(dict);
  type(e, U"ㄓㄡ ㄐㄧㄝˊㄌㄨㄣˊ");
  const auto& c = e.candidates();
  TEST_ASSERT_TRUE(c.size() >= 4);
  TEST_ASSERT_EQUAL_STRING("周杰倫", c[0].text.c_str());
  TEST_ASSERT_EQUAL_UINT8(3, c[0].consumes);
  TEST_ASSERT_FALSE(c[0].association);
  TEST_ASSERT_EQUAL_STRING("周", c[1].text.c_str());
  TEST_ASSERT_EQUAL_STRING("州", c[2].text.c_str());
  TEST_ASSERT_EQUAL_STRING("洲", c[3].text.c_str());
  TEST_ASSERT_EQUAL_UINT8(1, c[1].consumes);
}

static void test_choose_phrase() {
  Engine e(dict);
  type(e, U"ㄓㄡ ㄐㄧㄝˊㄌㄨㄣˊ");
  e.choose(0);
  TEST_ASSERT_EQUAL_STRING("周杰倫", e.committed().c_str());
  TEST_ASSERT_FALSE(e.hasPending());
}

static void test_choose_char_then_rest() {
  Engine e(dict);
  type(e, U"ㄓㄡ ㄐㄧㄝˊㄌㄨㄣˊ");
  e.choose(1);  // 周
  TEST_ASSERT_EQUAL_STRING("周", e.committed().c_str());
  TEST_ASSERT_EQUAL_STRING("ㄐㄧㄝˊㄌㄨㄣˊ", e.pending().c_str());
  const auto& c = e.candidates();
  TEST_ASSERT_EQUAL(3, c.size());
  TEST_ASSERT_EQUAL_STRING("結", c[0].text.c_str());
  TEST_ASSERT_EQUAL_STRING("節", c[1].text.c_str());
  TEST_ASSERT_EQUAL_STRING("傑", c[2].text.c_str());
}

static void test_association() {
  Engine e(dict);
  type(e, U"ㄓㄡ ");
  e.choose(0);  // 周
  const auto& c = e.candidates();
  TEST_ASSERT_EQUAL(2, c.size());
  TEST_ASSERT_EQUAL_STRING("末", c[0].text.c_str());
  TEST_ASSERT_EQUAL_STRING("杰倫", c[1].text.c_str());
  TEST_ASSERT_TRUE(c[0].association);
  e.choose(1);
  TEST_ASSERT_EQUAL_STRING("周杰倫", e.committed().c_str());
}

static void test_association_cleared() {
  Engine e(dict);
  type(e, U"ㄓㄡ ");
  e.choose(0);
  TEST_ASSERT_FALSE(e.candidates().empty());
  e.pressSymbol(U'ㄅ');
  for (const auto& c : e.candidates()) TEST_ASSERT_FALSE(c.association);
}

static void test_space_commits() {
  Engine e(dict);
  type(e, U"ㄓㄡ ");  // syllable complete, nothing composing
  e.pressSpace();
  TEST_ASSERT_EQUAL_STRING("周", e.committed().c_str());
  TEST_ASSERT_FALSE(e.hasPending());
}

static void test_space_literal() {
  Engine e(dict);
  e.pressSpace();
  TEST_ASSERT_EQUAL_STRING(" ", e.committed().c_str());
}

static void test_backspace_order() {
  Engine e(dict);
  type(e, U"ㄓㄡ ");
  e.pressSymbol(U'ㄐ');
  e.backspace();
  TEST_ASSERT_EQUAL_STRING("ㄓㄡ", e.pending().c_str());
  e.backspace();
  TEST_ASSERT_EQUAL_STRING("", e.pending().c_str());
  type(e, U"ㄓㄡ ");
  e.choose(0);
  TEST_ASSERT_EQUAL_STRING("周", e.committed().c_str());
  e.backspace();
  TEST_ASSERT_EQUAL_STRING("", e.committed().c_str());
}

static void test_buffer_overflow() {
  Engine e(dict);
  for (int i = 0; i < 9; ++i) type(e, U"ㄓㄡ ");
  TEST_ASSERT_TRUE(e.committed().rfind("周", 0) == 0);
  std::string eight;
  for (int i = 0; i < 8; ++i) eight += "ㄓㄡ";
  TEST_ASSERT_EQUAL_STRING(eight.c_str(), e.pending().c_str());
}

static void test_mixed_text() {
  Engine e(dict);
  e.insertText("Jay ");
  type(e, U"ㄓㄡ ");
  e.choose(0);
  TEST_ASSERT_EQUAL_STRING("Jay 周", e.committed().c_str());
}

static void test_set_text_and_clear() {
  Engine e(dict);
  e.setText("晴天");
  TEST_ASSERT_EQUAL_STRING("晴天", e.committed().c_str());
  e.clearAll();
  TEST_ASSERT_EQUAL_STRING("", e.committed().c_str());
  TEST_ASSERT_FALSE(e.hasPending());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_phrase_first);
  RUN_TEST(test_choose_phrase);
  RUN_TEST(test_choose_char_then_rest);
  RUN_TEST(test_association);
  RUN_TEST(test_association_cleared);
  RUN_TEST(test_space_commits);
  RUN_TEST(test_space_literal);
  RUN_TEST(test_backspace_order);
  RUN_TEST(test_buffer_overflow);
  RUN_TEST(test_mixed_text);
  RUN_TEST(test_set_text_and_clear);
  return UNITY_END();
}
