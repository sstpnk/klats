#pragma once
#include "unicode.h"

#include <string_view>

namespace klats {

// Offset of the last whitespace-delimited word on the current line. The suffix includes trailing
// spaces, so replacing it keeps the caret in the same position. npos means there is no word.
inline size_t lastWordStart(std::wstring_view prefix) {
    size_t line = prefix.find_last_of(L"\r\n");
    size_t first = line == std::wstring_view::npos ? 0 : line + 1;
    size_t end = prefix.size();
    while (end > first && unicode::isWhitespace(prefix[end - 1])) --end;
    if (end == first) return std::wstring_view::npos;
    size_t start = end;
    while (start > first && !unicode::isWhitespace(prefix[start - 1])) --start;
    return start;
}

}  // namespace klats
