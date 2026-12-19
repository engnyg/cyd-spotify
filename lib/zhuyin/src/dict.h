// Read-only Zhuyin dictionary over a flash-resident blob (no copies into RAM).
//
// Blob format "ZYD1" (little-endian), written by tools/build_dict.py:
//   0  "ZYD1"
//   4  u32 nChars      8 u32 n2      12 u32 n3      16 u32 n4
//   20 u32 offChars    24 u32 offP2  28 u32 offP3   32 u32 offP4
//   36 u32 offF2       40 u32 offF3  44 u32 offF4
//   chars : nChars x {u16 syl, u16 codepoint}, sorted by (syl & 0x7FFF, hidden, frequency desc).
//           syl bit 15 = hidden (reading used only inside phrases, never offered alone).
//   pN    : nN x N u16 char indices (phrases of length N), sorted by (syllables, frequency desc).
//   fN    : nN u8 frequency bucket per phrase (for ranking associations).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zy {

class Dict {
 public:
  bool load(const uint8_t* blob, size_t len);
  // Single characters for a syllable, most frequent first. Appends; returns the count appended.
  size_t charsFor(uint16_t syl, std::vector<std::string>& out, size_t max) const;
  // Phrases whose reading is exactly syls[0..n), most frequent first. Appends.
  size_t phrasesExact(const uint16_t* syls, size_t n, std::vector<std::string>& out, size_t max) const;
  // Phrases starting with firstChar, returned without that first character, most frequent first.
  size_t associations(const std::string& firstChar, std::vector<std::string>& out, size_t max) const;

 private:
  uint32_t u32(size_t off) const;
  uint16_t u16(size_t off) const;
  uint16_t charSyl(uint32_t idx) const;
  uint16_t charCp(uint32_t idx) const;
  uint16_t phraseChar(int len, uint32_t i, int k) const;
  int comparePhrase(int len, uint32_t i, const uint16_t* syls) const;
  std::string phraseText(int len, uint32_t i, int from) const;

  const uint8_t* blob_ = nullptr;
  size_t len_ = 0;
  uint32_t nChars_ = 0, n_[5] = {}, offChars_ = 0, offP_[5] = {}, offF_[5] = {};
};

}  // namespace zy
