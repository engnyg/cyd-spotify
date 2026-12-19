#include "engine.h"

#include <algorithm>

namespace zy {
namespace {
constexpr size_t kMaxPhrases = 20;
constexpr size_t kMaxChars = 80;
constexpr size_t kMaxAssociations = 20;

// Byte length of the last UTF-8 character in s (0 when empty).
size_t lastCharLen(const std::string& s) {
  if (s.empty()) return 0;
  size_t i = s.size() - 1;
  while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
  return s.size() - i;
}
}  // namespace

Engine::Engine(const Dict& dict) : dict_(dict) {}

std::string Engine::pending() const {
  std::string s;
  for (uint16_t syl : buffer_) s += syllableText(syl);
  return s + composer_.display();
}

void Engine::push(const std::string& text, uint8_t consumes, bool association) {
  for (const Candidate& c : candidates_)
    if (c.text == text) return;
  candidates_.push_back(Candidate{text, consumes, association});
}

void Engine::rebuild() {
  candidates_.clear();
  const size_t n = buffer_.size();
  if (n == 0) return;
  std::vector<std::string> found;
  // Longest phrase match first (dictionary phrases are 2-4 syllables), then single characters.
  for (size_t k = std::min<size_t>(n, 4); k >= 2; --k) {
    found.clear();
    dict_.phrasesExact(buffer_.data(), k, found, kMaxPhrases);
    for (const std::string& t : found) push(t, uint8_t(k), false);
  }
  found.clear();
  dict_.charsFor(buffer_[0], found, kMaxChars);
  for (const std::string& t : found) push(t, 1, false);
}

void Engine::associate() {
  candidates_.clear();
  const size_t len = lastCharLen(committed_);
  if (!len) return;
  std::vector<std::string> found;
  dict_.associations(committed_.substr(committed_.size() - len), found, kMaxAssociations);
  for (const std::string& t : found) push(t, 0, true);
}

void Engine::addSyllable(uint16_t syl) {
  if (buffer_.size() >= kMaxBuffer) {
    rebuild();
    if (!candidates_.empty()) choose(0);
    if (buffer_.size() >= kMaxBuffer) buffer_.erase(buffer_.begin());  // no candidate at all: drop
  }
  buffer_.push_back(syl);
  rebuild();
}

void Engine::pressSymbol(char32_t symbol) {
  if (composer_.press(symbol)) {
    addSyllable(composer_.take());
  } else {
    rebuild();  // a new symbol ends any association list
  }
}

void Engine::pressSpace() {
  if (!composer_.empty()) {
    composer_.pressSpace();
    addSyllable(composer_.take());
  } else if (!buffer_.empty()) {
    if (candidates_.empty()) rebuild();
    if (!candidates_.empty()) choose(0);
  } else {
    committed_ += ' ';
    candidates_.clear();
  }
}

void Engine::backspace() {
  if (!composer_.empty()) {
    composer_.backspace();
  } else if (!buffer_.empty()) {
    buffer_.pop_back();
  } else {
    committed_.resize(committed_.size() - lastCharLen(committed_));
  }
  rebuild();
}

void Engine::choose(size_t index) {
  if (index >= candidates_.size()) return;
  const Candidate c = candidates_[index];
  committed_ += c.text;
  if (!c.association) {
    const size_t used = std::min<size_t>(c.consumes, buffer_.size());
    buffer_.erase(buffer_.begin(), buffer_.begin() + used);
  }
  if (buffer_.empty() && composer_.empty()) associate();
  else rebuild();
}

void Engine::clearAll() {
  composer_.clear();
  buffer_.clear();
  committed_.clear();
  candidates_.clear();
}

void Engine::insertText(const std::string& text) {
  committed_ += text;
  candidates_.clear();
  if (!buffer_.empty()) rebuild();
}

void Engine::setText(const std::string& text) {
  clearAll();
  committed_ = text;
}

}  // namespace zy
