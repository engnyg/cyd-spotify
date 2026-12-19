#include "dict.h"

#include <algorithm>
#include <cstring>

namespace zy {
namespace {
constexpr uint16_t kHidden = 0x8000;
constexpr size_t kHeaderSize = 48;

void appendUtf8(std::string& s, uint32_t cp) {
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

bool firstCodepoint(const std::string& s, uint32_t& cp) {
  if (s.empty()) return false;
  unsigned char c = s[0];
  if (c < 0x80) {
    cp = c;
    return true;
  }
  if ((c >> 5) == 6 && s.size() >= 2) {
    cp = ((c & 0x1F) << 6) | (s[1] & 0x3F);
    return true;
  }
  if ((c >> 4) == 14 && s.size() >= 3) {
    cp = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    return true;
  }
  return false;
}
}  // namespace

uint32_t Dict::u32(size_t off) const {
  uint32_t v;
  memcpy(&v, blob_ + off, 4);
  return v;
}

uint16_t Dict::u16(size_t off) const {
  uint16_t v;
  memcpy(&v, blob_ + off, 2);
  return v;
}

bool Dict::load(const uint8_t* blob, size_t len) {
  if (!blob || len < kHeaderSize || memcmp(blob, "ZYD1", 4) != 0) return false;
  blob_ = blob;
  len_ = len;
  nChars_ = u32(4);
  n_[2] = u32(8);
  n_[3] = u32(12);
  n_[4] = u32(16);
  offChars_ = u32(20);
  offP_[2] = u32(24);
  offP_[3] = u32(28);
  offP_[4] = u32(32);
  offF_[2] = u32(36);
  offF_[3] = u32(40);
  offF_[4] = u32(44);
  if (offChars_ + size_t(nChars_) * 4 > len) return false;
  for (int n = 2; n <= 4; ++n) {
    if (offP_[n] + size_t(n_[n]) * n * 2 > len || offF_[n] + n_[n] > len) return false;
  }
  return true;
}

uint16_t Dict::charSyl(uint32_t idx) const { return u16(offChars_ + idx * 4); }
uint16_t Dict::charCp(uint32_t idx) const { return u16(offChars_ + idx * 4 + 2); }
uint16_t Dict::phraseChar(int len, uint32_t i, int k) const { return u16(offP_[len] + (size_t(i) * len + k) * 2); }

int Dict::comparePhrase(int len, uint32_t i, const uint16_t* syls) const {
  for (int k = 0; k < len; ++k) {
    uint16_t s = charSyl(phraseChar(len, i, k)) & ~kHidden;
    if (s != syls[k]) return s < syls[k] ? -1 : 1;
  }
  return 0;
}

std::string Dict::phraseText(int len, uint32_t i, int from) const {
  std::string s;
  for (int k = from; k < len; ++k) appendUtf8(s, charCp(phraseChar(len, i, k)));
  return s;
}

size_t Dict::charsFor(uint16_t syl, std::vector<std::string>& out, size_t max) const {
  if (!blob_) return 0;
  // Lower bound on (syl & 0x7FFF).
  uint32_t lo = 0, hi = nChars_;
  while (lo < hi) {
    uint32_t mid = (lo + hi) / 2;
    if ((charSyl(mid) & ~kHidden) < syl) lo = mid + 1;
    else hi = mid;
  }
  size_t added = 0;
  for (uint32_t i = lo; i < nChars_ && added < max; ++i) {
    uint16_t s = charSyl(i);
    if ((s & ~kHidden) != syl) break;
    if (s & kHidden) continue;
    std::string t;
    appendUtf8(t, charCp(i));
    out.push_back(t);
    ++added;
  }
  return added;
}

size_t Dict::phrasesExact(const uint16_t* syls, size_t n, std::vector<std::string>& out, size_t max) const {
  if (!blob_ || n < 2 || n > 4) return 0;
  const int len = int(n);
  uint32_t lo = 0, hi = n_[len];
  while (lo < hi) {
    uint32_t mid = (lo + hi) / 2;
    if (comparePhrase(len, mid, syls) < 0) lo = mid + 1;
    else hi = mid;
  }
  size_t added = 0;
  for (uint32_t i = lo; i < n_[len] && added < max && comparePhrase(len, i, syls) == 0; ++i) {
    out.push_back(phraseText(len, i, 0));
    ++added;
  }
  return added;
}

size_t Dict::associations(const std::string& firstChar, std::vector<std::string>& out, size_t max) const {
  uint32_t cp;
  if (!blob_ || max == 0 || !firstCodepoint(firstChar, cp)) return 0;
  // Linear scan of all phrases (a few hundred KB of flash, once per committed character),
  // keeping the `max` most frequent.
  struct Hit {
    uint8_t freq;
    int len;
    uint32_t i;
  };
  std::vector<Hit> hits;
  for (int len = 2; len <= 4; ++len) {
    for (uint32_t i = 0; i < n_[len]; ++i) {
      if (charCp(phraseChar(len, i, 0)) != cp) continue;
      uint8_t f = blob_[offF_[len] + i];
      if (hits.size() < max) {
        hits.push_back({f, len, i});
      } else {
        auto worst = std::min_element(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.freq < b.freq; });
        if (f > worst->freq) *worst = {f, len, i};
      }
    }
  }
  std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.freq > b.freq; });
  size_t added = 0;
  for (const Hit& h : hits) {
    std::string t = phraseText(h.len, h.i, 1);
    if (std::find(out.begin(), out.end(), t) != out.end()) continue;
    out.push_back(t);
    ++added;
  }
  return added;
}

}  // namespace zy
