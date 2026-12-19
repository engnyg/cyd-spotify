#include "syllable.h"

namespace zy {
namespace {
const char32_t kInitials[] = U"ㄅㄆㄇㄈㄉㄊㄋㄌㄍㄎㄏㄐㄑㄒㄓㄔㄕㄖㄗㄘㄙ";
const char32_t kMedials[] = U"ㄧㄨㄩ";
const char32_t kFinals[] = U"ㄚㄛㄜㄝㄞㄟㄠㄡㄢㄣㄤㄥㄦ";

int indexOf(const char32_t* set, char32_t c) {
  for (int i = 0; set[i]; ++i)
    if (set[i] == c) return i + 1;
  return 0;
}

// Minimal UTF-8 decoder; returns false on malformed input.
bool nextCodepoint(const std::string& s, size_t& i, char32_t& cp) {
  unsigned char c = static_cast<unsigned char>(s[i]);
  int extra = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
  if (extra < 0) return false;
  cp = extra == 0 ? c : (c & (0x3F >> extra));
  for (int k = 1; k <= extra; ++k) {
    if (i + k >= s.size()) return false;
    cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
  }
  i += extra + 1;
  return true;
}
}  // namespace

uint16_t packSyllable(uint8_t initial, uint8_t medial, uint8_t final_, uint8_t tone) {
  return uint16_t((initial << 9) | (medial << 7) | (final_ << 3) | tone);
}

bool parseZhuyin(const std::string& utf8, uint16_t& code) {
  uint8_t ini = 0, med = 0, fin = 0, tone = 1;
  size_t i = 0;
  while (i < utf8.size()) {
    char32_t cp;
    if (!nextCodepoint(utf8, i, cp)) return false;
    int k;
    if ((k = indexOf(kInitials, cp)) && !ini) {
      ini = uint8_t(k);
    } else if ((k = indexOf(kMedials, cp)) && !med) {
      med = uint8_t(k);
    } else if ((k = indexOf(kFinals, cp)) && !fin) {
      fin = uint8_t(k);
    } else if (cp == U'ˊ') {
      tone = 2;
    } else if (cp == U'ˇ') {
      tone = 3;
    } else if (cp == U'ˋ') {
      tone = 4;
    } else if (cp == U'˙') {
      tone = 5;
    } else {
      return false;
    }
  }
  if (!ini && !med && !fin) return false;
  code = packSyllable(ini, med, fin, tone);
  return true;
}

}  // namespace zy
