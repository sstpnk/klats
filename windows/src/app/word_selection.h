#pragma once
#include "foreground.h"

#include <memory>
#include <string>

namespace klats::app {

// Reads the word at the caret without changing the selection. Only select() makes a visible
// selection, limited to that word and its trailing whitespace. No typing history is kept.
class WordSelection {
public:
    explicit WordSelection(const Foreground& foreground);
    ~WordSelection();
    WordSelection(const WordSelection&) = delete;
    WordSelection& operator=(const WordSelection&) = delete;

    bool prepare();
    bool select();
    bool unchanged() const;
    const std::wstring& text() const;
    const wchar_t* failure() const;
    void committed();

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace klats::app
