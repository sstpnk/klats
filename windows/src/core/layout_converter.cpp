#include "layout_converter.h"

#include "unicode.h"

namespace klats {

Direction detectDirection(std::wstring_view text, const LayoutTable& a, const LayoutTable& b, Direction tieBreak) {
    int onlyA = 0;
    int onlyB = 0;
    unicode::forEachGrapheme(text, [&](std::wstring_view character) {
        bool inA = a.contains(character);
        bool inB = b.contains(character);
        if (inA && !inB) ++onlyA;
        if (inB && !inA) ++onlyB;
    });
    if (onlyA == onlyB) return tieBreak;
    return onlyA > onlyB ? Direction::AToB : Direction::BToA;
}

Conversion convertLayout(std::wstring_view text, const LayoutTable& a, const LayoutTable& b, Direction tieBreak) {
    Direction direction = detectDirection(text, a, b, tieBreak);
    std::wstring result;
    result.reserve(text.size());
    // Punctuation shared by both layouts follows its word. Unique characters always swap in
    // their own direction, including when both alphabets occur inside the same word.
    while (!text.empty()) {
        size_t length = 0;
        while (length < text.size() && !unicode::isWhitespace(text[length])) ++length;
        if (length == 0) {
            result += text.front();
            text.remove_prefix(1);
            continue;
        }
        auto word = text.substr(0, length);
        Direction wordDirection = detectDirection(word, a, b, direction);
        direction = wordDirection;
        unicode::forEachGrapheme(word, [&](std::wstring_view character) {
            auto inA = a.stroke(character);
            auto inB = b.stroke(character);
            bool forward = inA && !inB ? true : inB && !inA ? false : wordDirection == Direction::AToB;
            const auto& stroke = forward ? inA : inB;
            const LayoutTable& target = forward ? b : a;
            if (stroke) {
                if (auto mapped = target.character(*stroke)) {
                    result += *mapped;
                    return;
                }
            }
            result += character;
        });
        text.remove_prefix(length);
    }
    return {std::move(result), direction};
}

}  // namespace klats
