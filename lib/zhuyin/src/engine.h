// Zhuyin phrase IME (spec 6.5): syllable buffer, phrase/char candidates, associations.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "dict.h"
#include "syllable.h"

namespace zy {

struct Candidate {
  std::string text;
  uint8_t consumes = 0;  // buffered syllables this candidate uses (0 for associations)
  bool association = false;
};

class Engine {
 public:
  explicit Engine(const Dict& dict);

  void pressSymbol(char32_t symbol);
  // Tone 1 while composing; otherwise commits the first candidate; otherwise inserts ' '.
  void pressSpace();
  // Composing symbol -> last buffered syllable -> last committed character.
  void backspace();
  void clearAll();
  void insertText(const std::string& text);  // English / 123 keyboards
  void setText(const std::string& text);     // restore the query when returning to the keyboard
  void choose(size_t index);

  const std::vector<Candidate>& candidates() const { return candidates_; }
  std::string committed() const { return committed_; }
  // Buffered syllables followed by the syllable being composed, e.g. "ㄐㄧㄝˊㄌㄨㄣˊ".
  std::string pending() const;
  bool hasPending() const { return !buffer_.empty() || !composer_.empty(); }

  static constexpr size_t kMaxBuffer = 8;

 private:
  void addSyllable(uint16_t syl);
  void rebuild();
  void associate();
  void push(const std::string& text, uint8_t consumes, bool association);

  const Dict& dict_;
  Composer composer_;
  std::vector<uint16_t> buffer_;
  std::string committed_;
  std::vector<Candidate> candidates_;
};

}  // namespace zy
