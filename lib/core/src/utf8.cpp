#include "utf8.h"

namespace sp {

bool utf8_next(const char*& p, uint32_t& cp) {
  const unsigned char c = static_cast<unsigned char>(*p);
  if (!c) return false;
  int extra;
  if (c < 0x80) {
    cp = c;
    extra = 0;
  } else if ((c >> 5) == 0x6) {
    cp = c & 0x1F;
    extra = 1;
  } else if ((c >> 4) == 0xE) {
    cp = c & 0x0F;
    extra = 2;
  } else if ((c >> 3) == 0x1E) {
    cp = c & 0x07;
    extra = 3;
  } else {
    return false;
  }
  for (int i = 1; i <= extra; ++i) {
    const unsigned char cc = static_cast<unsigned char>(p[i]);
    if ((cc >> 6) != 0x2) return false;
    cp = (cp << 6) | (cc & 0x3F);
  }
  p += extra + 1;
  return true;
}

void truncate_utf8(std::string& s, size_t maxBytes) {
  if (s.size() <= maxBytes) return;
  static const char kEllipsis[] = "\xE2\x80\xA6";  // …
  const size_t budget = maxBytes >= 3 ? maxBytes - 3 : 0;
  size_t cut = 0;
  const char* p = s.c_str();
  const char* start = p;
  uint32_t cp;
  while (*p) {
    const char* before = p;
    if (!utf8_next(p, cp)) break;
    if (size_t(p - start) > budget) {
      p = before;
      break;
    }
    cut = size_t(p - start);
  }
  s.resize(cut);
  if (maxBytes >= 3) s += kEllipsis;
}

}  // namespace sp
