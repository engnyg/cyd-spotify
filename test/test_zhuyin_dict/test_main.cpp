#include <unity.h>

#include <string>
#include <vector>

#include "dict.h"
#include "mini_dict.h"
#include "syllable.h"
#include "zhuyin_dict.h"

using namespace zy;

void setUp() {}
void tearDown() {}

static uint16_t syl(const char* s) {
  uint16_t c = 0;
  TEST_ASSERT_TRUE_MESSAGE(parseZhuyin(s, c), s);
  return c;
}

static Dict mini() {
  Dict d;
  TEST_ASSERT_TRUE(d.load(mini_dict_blob, mini_dict_blob_len));
  return d;
}

static void test_parse_zhuyin() {
  uint16_t c = 0;
  TEST_ASSERT_TRUE(parseZhuyin("ㄓㄡ", c));
  TEST_ASSERT_EQUAL_UINT16(packSyllable(15, 0, 8, 1), c);  // ㄓ=15, ㄡ=8, tone 1
  TEST_ASSERT_TRUE(parseZhuyin("ㄐㄧㄝˊ", c));
  TEST_ASSERT_EQUAL_UINT16(packSyllable(12, 1, 4, 2), c);
  TEST_ASSERT_TRUE(parseZhuyin("ㄦ", c));
  TEST_ASSERT_EQUAL_UINT16(packSyllable(0, 0, 13, 1), c);
  TEST_ASSERT_TRUE(parseZhuyin("ㄅㄚ˙", c));
  TEST_ASSERT_EQUAL_UINT16(packSyllable(1, 0, 1, 5), c);
  TEST_ASSERT_FALSE(parseZhuyin("abc", c));
  TEST_ASSERT_FALSE(parseZhuyin("", c));
}

static void test_chars_for() {
  Dict d = mini();
  std::vector<std::string> out;
  TEST_ASSERT_EQUAL(3, d.charsFor(syl("ㄓㄡ"), out, 10));
  TEST_ASSERT_EQUAL_STRING("周", out[0].c_str());
  TEST_ASSERT_EQUAL_STRING("州", out[1].c_str());
  TEST_ASSERT_EQUAL_STRING("洲", out[2].c_str());
  out.clear();
  TEST_ASSERT_EQUAL(2, d.charsFor(syl("ㄓㄡ"), out, 2));
  out.clear();
  // 杰 only appears inside 周杰倫: it must not be offered as a single character.
  TEST_ASSERT_EQUAL(3, d.charsFor(syl("ㄐㄧㄝˊ"), out, 10));
  TEST_ASSERT_EQUAL_STRING("結", out[0].c_str());
  TEST_ASSERT_EQUAL_STRING("節", out[1].c_str());
  TEST_ASSERT_EQUAL_STRING("傑", out[2].c_str());
}

static void test_phrase_exact() {
  Dict d = mini();
  std::vector<std::string> out;
  uint16_t s3[3] = {syl("ㄓㄡ"), syl("ㄐㄧㄝˊ"), syl("ㄌㄨㄣˊ")};
  TEST_ASSERT_EQUAL(1, d.phrasesExact(s3, 3, out, 10));
  TEST_ASSERT_EQUAL_STRING("周杰倫", out[0].c_str());
  out.clear();
  TEST_ASSERT_EQUAL(0, d.phrasesExact(s3, 2, out, 10));
}

static void test_associations() {
  Dict d = mini();
  std::vector<std::string> out;
  TEST_ASSERT_EQUAL(2, d.associations("周", out, 10));
  TEST_ASSERT_EQUAL_STRING("末", out[0].c_str());
  TEST_ASSERT_EQUAL_STRING("杰倫", out[1].c_str());
  out.clear();
  TEST_ASSERT_EQUAL(0, d.associations("洲", out, 10));
}

static void test_real_dict_loads() {
  Dict d;
  TEST_ASSERT_TRUE(d.load(zhuyin_dict_blob, zhuyin_dict_blob_len));
  TEST_ASSERT_TRUE(zhuyin_dict_blob_len <= 524288);
  std::vector<std::string> out;
  // McBopomofo ranks 洲 (4594) just above 周 (4254); 周 must be in the first three.
  TEST_ASSERT_EQUAL(3, d.charsFor(syl("ㄓㄡ"), out, 3));
  TEST_ASSERT_TRUE(out[0] == "周" || out[1] == "周" || out[2] == "周");
  out.clear();
  uint16_t s3[3] = {syl("ㄓㄡ"), syl("ㄐㄧㄝˊ"), syl("ㄌㄨㄣˊ")};
  TEST_ASSERT_TRUE(d.phrasesExact(s3, 3, out, 5) > 0);
  TEST_ASSERT_EQUAL_STRING("周杰倫", out[0].c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_parse_zhuyin);
  RUN_TEST(test_chars_for);
  RUN_TEST(test_phrase_exact);
  RUN_TEST(test_associations);
  RUN_TEST(test_real_dict_loads);
  return UNITY_END();
}
