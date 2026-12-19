// UTF-8 helpers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sp {

// Decodes one code point and advances p. False on malformed input or end of string.
bool utf8_next(const char*& p, uint32_t& cp);
// Truncates to at most maxBytes on a character boundary, ending with "…" when cut.
void truncate_utf8(std::string& s, size_t maxBytes);

}  // namespace sp
