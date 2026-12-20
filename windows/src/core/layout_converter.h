#pragma once
#include "layout_table.h"

#include <string>
#include <string_view>

namespace klats {

// Re-types text as if the same keys had been pressed in the other layout.
enum class Direction { AToB, BToA };

struct Conversion {
    std::wstring text;
    Direction direction;
};

// The source layout is the one that owns more of the text's characters. Characters present in both
// layouts (digits, most punctuation) do not vote. A tie falls back to `tieBreak`, which the app
// derives from the layout of the focused window.
Direction detectDirection(std::wstring_view text, const LayoutTable& a, const LayoutTable& b,
                          Direction tieBreak = Direction::AToB);

// Unique characters swap independently; shared punctuation follows the direction of its word.
// The returned direction follows the last word, for the layout used after replacement.
Conversion convertLayout(std::wstring_view text, const LayoutTable& a, const LayoutTable& b,
                         Direction tieBreak = Direction::AToB);

}  // namespace klats
