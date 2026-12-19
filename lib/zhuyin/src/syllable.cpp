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

namespace {
void appendCp(std::string& s, char32_t cp) {
  if (cp < 0x80) {
    s += char(cp);
  } else if (cp < 0x800) {
    s += char(0xC0 | (cp >> 6));
    s += char(0x80 | (cp & 0x3F));
  } else {
    s += char(0xE0 | (cp >> 12));
    s += char(0x80 | ((cp >> 6) & 0x3F));
    s += char(0x80 | (cp & 0x3F));
  }
}
const char32_t kToneMarks[] = {0, 0, U'ˊ', U'ˇ', U'ˋ', U'˙'};
}  // namespace

std::string syllableText(uint16_t code) {
  std::string s;
  uint8_t ini = (code >> 9) & 0x1F, med = (code >> 7) & 0x3, fin = (code >> 3) & 0xF, tone = code & 0x7;
  if (ini) appendCp(s, kInitials[ini - 1]);
  if (med) appendCp(s, kMedials[med - 1]);
  if (fin) appendCp(s, kFinals[fin - 1]);
  if (tone >= 2 && tone <= 5) appendCp(s, kToneMarks[tone]);
  return s;
}

bool Composer::press(char32_t symbol) {
  int k;
  int slot = -1;
  if ((k = indexOf(kInitials, symbol))) slot = 0;
  else if ((k = indexOf(kMedials, symbol))) slot = 1;
  else if ((k = indexOf(kFinals, symbol))) slot = 2;
  if (slot >= 0) {
    slot_[slot] = uint8_t(k);
    order_[slot] = ++presses_;
    return false;
  }
  uint8_t tone = symbol == U'ˊ' ? 2 : symbol == U'ˇ' ? 3 : symbol == U'ˋ' ? 4 : symbol == U'˙' ? 5 : 0;
  if (!tone || empty()) return false;
  tone_ = tone;
  return true;
}

bool Composer::pressSpace() {
  if (empty()) return false;
  tone_ = 1;
  return true;
}

bool Composer::backspace() {
  int last = -1;
  for (int i = 0; i < 3; ++i)
    if (order_[i] && (last < 0 || order_[i] > order_[last])) last = i;
  if (last < 0) return false;
  slot_[last] = 0;
  order_[last] = 0;
  return true;
}

bool Composer::empty() const { return !slot_[0] && !slot_[1] && !slot_[2]; }

std::string Composer::display() const {
  std::string s;
  if (slot_[0]) appendCp(s, kInitials[slot_[0] - 1]);
  if (slot_[1]) appendCp(s, kMedials[slot_[1] - 1]);
  if (slot_[2]) appendCp(s, kFinals[slot_[2] - 1]);
  return s;
}

uint16_t Composer::take() {
  uint16_t code = packSyllable(slot_[0], slot_[1], slot_[2], tone_ ? tone_ : 1);
  clear();
  return code;
}

void Composer::clear() {
  slot_[0] = slot_[1] = slot_[2] = 0;
  order_[0] = order_[1] = order_[2] = 0;
  presses_ = 0;
  tone_ = 0;
}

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
