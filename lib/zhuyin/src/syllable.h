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
// Renders a syllable code back to Zhuyin, e.g. "ㄐㄧㄝˊ" (tone 1 has no mark).
std::string syllableText(uint16_t code);

// Builds one syllable from Daqian key presses (standard Zhuyin IME rules).
class Composer {
 public:
  // symbol: a Zhuyin letter or a tone mark ˊˇˋ˙. Returns true when the syllable is complete
  // (a tone was given); collect it with take().
  bool press(char32_t symbol);
  // Tone 1. False when nothing has been typed.
  bool pressSpace();
  // Removes the most recently pressed symbol. False when already empty.
  bool backspace();
  bool empty() const;
  // Pending symbols in initial/medial/final order, e.g. "ㄐㄧㄝ".
  std::string display() const;
  // Returns the completed syllable and clears the composer.
  uint16_t take();
  void clear();

 private:
  uint8_t slot_[3] = {};   // initial, medial, final indices
  uint8_t order_[3] = {};  // press order per slot (0 = empty)
  uint8_t presses_ = 0;
  uint8_t tone_ = 0;
};

}  // namespace zy
