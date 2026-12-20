#pragma once
#include <charconv>
#include <concepts>
#include <string>

namespace klats {

// Integer-only formatting avoids linking the locale/float printf machinery into the tray EXE.
template <std::integral Number>
std::wstring decimal(Number value, size_t width = 0) {
    char buffer[32];  // enough for every standard integer type, including the sign
    auto end = std::to_chars(buffer, buffer + sizeof buffer, value).ptr;
    std::wstring result(buffer, end);
    if (result.size() < width) result.insert(result.front() == L'-' ? 1 : 0, width - result.size(), L'0');
    return result;
}

}  // namespace klats
