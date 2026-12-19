// Zhuyin (Bopomofo) syllable encoding (plan Task 8/9).
//   initial 0-21: none, ㄅㄆㄇㄈㄉㄊㄋㄌㄍㄎㄏㄐㄑㄒㄓㄔㄕㄖㄗㄘㄙ
//   medial  0-3 : none, ㄧㄨㄩ
//   final   0-13: none, ㄚㄛㄜㄝㄞㄟㄠㄡㄢㄣㄤㄥㄦ
//   tone    1-5 : 1 (none / space), ˊ, ˇ, ˋ, ˙
// code = initial<<9 | medial<<7 | final<<3 | tone   (fits in 14 bits; bit 15 is free)
#pragma once

#include <cstdint>
#include <string>

namespace zy {

uint16_t packSyllable(uint8_t initial, uint8_t medial, uint8_t final_, uint8_t tone);
// Parses e.g. "ㄐㄧㄝˊ" or "ㄅㄚ˙". No tone mark means tone 1. False for anything else.
bool parseZhuyin(const std::string& utf8, uint16_t& code);

}  // namespace zy
