#pragma once
#include "unicode.h"

#include <string_view>

namespace klats {

// Offset of the last whitespace-delimited word on the current line. The suffix includes trailing
// spaces, so replacing it keeps the caret in the same position. npos means there is no word.
inline size_t lastWordStart(std::wstring_view prefix) {
    size_t end = prefix.size();
    while (end && unicode::isWhitespace(prefix[end - 1])) --end;
    if (!end) return std::wstring_view::npos;
    size_t start = end;
    while (start && !unicode::isWhitespace(prefix[start - 1])) --start;
    return start;
}

}  // namespace klats
