#include "word_selection.h"

#include "hook_thread.h"
#include "core/last_word.h"
#include "core/number.h"
#include "clipboard.h"

#include <objbase.h>
#include <oleauto.h>
#include <UIAutomationClient.h>
#include <wrl/client.h>

#include <optional>
#include <vector>
#include <algorithm>

namespace klats::app {
namespace {

using Microsoft::WRL::ComPtr;
constexpr size_t kContext = 8192;
constexpr DWORD kMessageMs = 150;

// Scintilla's pointer-free editor messages. Its byte positions are independent of UTF-16.
constexpr UINT kGetChar = 2007, kGetPosition = 2008, kGetAnchor = 2009, kGetCodePage = 2137, kSetSelection = 2160;

std::optional<LRESULT> message(HWND window, UINT id, WPARAM wParam = 0, LPARAM lParam = 0) {
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(window, id, wParam, lParam, SMTO_ABORTIFHUNG | SMTO_BLOCK, kMessageMs, &result)) return std::nullopt;
    return static_cast<LRESULT>(result);
}

std::optional<std::wstring> rangeText(IUIAutomationTextRange* range) {
    BSTR data = nullptr;
    HRESULT hr = range->GetText(static_cast<int>(kContext + 1), &data);
    std::optional<std::wstring> result;
    if (SUCCEEDED(hr) && SysStringLen(data) <= kContext) result.emplace(data ? data : L"", SysStringLen(data));
    SysFreeString(data);
    return result;
}

bool endpointsMatch(IUIAutomationTextRange* a, IUIAutomationTextRange* b) {
    int start = 1, end = 1;
    return SUCCEEDED(a->CompareEndpoints(TextPatternRangeEndpoint_Start, b, TextPatternRangeEndpoint_Start, &start)) && start == 0 &&
           SUCCEEDED(a->CompareEndpoints(TextPatternRangeEndpoint_End, b, TextPatternRangeEndpoint_End, &end)) && end == 0;
}

}  // namespace

struct WordSelection::State {
    explicit State(const Foreground& f) : foreground(f), inputBefore(HookThread::lastTypedAt()) {}
    ~State() {
        word.Reset();
        caret.Reset();
        pattern.Reset();
        focusedElement.Reset();
        automation.Reset();
        if (SUCCEEDED(apartment)) CoUninitialize();
    }

    bool focused() const {
        if (!focusUnchanged(foreground) || HookThread::lastTypedAt() != inputBefore) return false;
        if (!automation || !focusedElement) return true;
        // Different browser fields share one HWND. Also guard the logical accessibility focus.
        ComPtr<IUIAutomationElement> current;
        BOOL same = FALSE;
        return SUCCEEDED(automation->GetFocusedElement(&current)) && current &&
               SUCCEEDED(automation->CompareElements(focusedElement.Get(), current.Get(), &same)) && same;
    }
    bool nativeRange(DWORD& start, DWORD& end) const {
        if (scintilla) {
            auto position = message(foreground.focus, kGetPosition);
            auto anchor = message(foreground.focus, kGetAnchor);
            if (!position || !anchor || *position < 0 || *anchor < 0) return false;
            start = static_cast<DWORD>(std::min(*position, *anchor));
            end = static_cast<DWORD>(std::max(*position, *anchor));
            return true;
        }
        return message(foreground.focus, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end)).has_value();
    }
    bool setNativeRange(DWORD start, DWORD end) const {
        return message(foreground.focus, scintilla ? kSetSelection : EM_SETSEL, start, end).has_value();
    }
    bool selectedRangeMatches() const {
        if (!focused()) return false;
        if (native) {
            DWORD start = 0, end = 0;
            return nativeRange(start, end) && start == wordStart && end == caretPosition;
        }
        ComPtr<IUIAutomationTextRangeArray> ranges;
        ComPtr<IUIAutomationTextRange> current;
        int length = 0;
        return pattern && SUCCEEDED(pattern->GetSelection(&ranges)) && ranges &&
               SUCCEEDED(ranges->get_Length(&length)) && length == 1 && SUCCEEDED(ranges->GetElement(0, &current)) &&
               current && endpointsMatch(current.Get(), word.Get());
    }

    bool prepareNative() {
        scintilla = foreground.focusClass == L"Scintilla";
        bool rich = _wcsnicmp(foreground.focusClass.c_str(), L"RichEdit", 8) == 0;
        if (!scintilla && !rich && foreground.focusClass != L"Edit") return false;
        native = true;
        if (!scintilla && (GetWindowLongPtrW(foreground.focus, GWL_STYLE) & ES_PASSWORD)) return false;
        DWORD start = 0, end = 0;
        if (!nativeRange(start, end)) return false;
        originalStart = start;
        originalEnd = end;
        caretPosition = end;
        std::wstring prefix;
        if (scintilla) {
            auto codePage = message(foreground.focus, kGetCodePage);
            if (!codePage) return false;
            UINT encoding = *codePage ? static_cast<UINT>(*codePage) : CP_ACP;
            std::string bytes;
            DWORD first = end;
            bool inWord = false, complete = false;
            ULONGLONG readStart = nowMs();
            while (first && bytes.size() < kContext) {
                if (nowMs() - readStart > 250) return false;
                auto c = message(foreground.focus, kGetChar, --first);
                if (!c) return false;
                // SCI_GETCHARAT is an 8-bit byte, including when its return value is sign-extended.
                auto byte = static_cast<unsigned char>(*c);
                if (!inWord && (byte == '\r' || byte == '\n')) return false;
                bool space = byte == ' ' || byte == '\t' || byte == '\r' || byte == '\n';
                if (inWord && space) { complete = true; break; }
                inWord |= !space;
                bytes += static_cast<char>(byte);
            }
            complete |= first == 0;
            std::reverse(bytes.begin(), bytes.end());
            if (bytes.empty()) return false;
            int units = MultiByteToWideChar(encoding, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
            if (units <= 0) return false;
            prefix.resize(units);
            MultiByteToWideChar(encoding, 0, bytes.data(), static_cast<int>(bytes.size()), prefix.data(), units);
            size_t at = lastWordStart(prefix);
            if (at == std::wstring::npos || (at == 0 && !complete)) return false;
            expected = prefix.substr(at);
            int count = WideCharToMultiByte(encoding, 0, expected.data(), static_cast<int>(expected.size()), nullptr, 0, nullptr, nullptr);
            if (count <= 0 || static_cast<DWORD>(count) > end) return false;
            wordStart = end - count;
        } else {
            auto length = message(foreground.focus, WM_GETTEXTLENGTH);
            if (!length || *length < 0 || *length > 512 * 1024 || end > static_cast<DWORD>(*length)) return false;
            std::vector<wchar_t> text(static_cast<size_t>(*length) + 1);
            auto copied = message(foreground.focus, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()));
            if (!copied || *copied != *length) return false;
            std::wstring contents(text.data(), static_cast<size_t>(*copied));
            if (rich) {
                // RichEdit uses one character per paragraph in its selection offsets, but
                // WM_GETTEXT exports that paragraph as CRLF.
                size_t written = 0;
                for (size_t i = 0; i < contents.size(); ++i) {
                    wchar_t c = contents[i];
                    contents[written++] = c;
                    if (c == L'\r' && i + 1 < contents.size() && contents[i + 1] == L'\n') ++i;
                }
                contents.resize(written);
            }
            if (end > contents.size()) return false;
            prefix.assign(contents.data(), end);
            size_t at = lastWordStart(prefix);
            if (at == std::wstring::npos) return false;
            wordStart = static_cast<DWORD>(at);
            expected = prefix.substr(at);
        }
        return !expected.empty() && focused();
    }

    bool prepareAutomation() {
        failure = L"UI Automation apartment unavailable";
        apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(apartment)) return false;
        failure = L"UI Automation client unavailable";
        if (FAILED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)))) return false;
        automation->put_ConnectionTimeout(250);
        automation->put_TransactionTimeout(250);
        automation->put_AutoSetFocus(FALSE);
        ComPtr<IUIAutomationTreeWalker> walker;
        failure = L"focused editor unavailable through UI Automation";
        if (FAILED(automation->get_RawViewWalker(&walker))) return false;
        failure = L"the editor has no accessible caret text pattern";
        ULONGLONG discoveryStart = nowMs();
        do {
            if (!focusUnchanged(foreground) || HookThread::lastTypedAt() != inputBefore) return false;
            ComPtr<IUIAutomationElement> element;
            if (SUCCEEDED(automation->GetFocusedElement(&element)) && element) {
                focusedElement = element;
                for (int depth = 0; element && depth < 32 && nowMs() - discoveryStart < 1000; ++depth) {
                    BOOL password = TRUE;
                    // Chromium can expose its focused editor from a renderer process rather than
                    // the process owning the HWND. Never search past a password field.
                    if (FAILED(element->get_CurrentIsPassword(&password))) break;
                    if (password) return false;
                    ComPtr<IUIAutomationTextPattern2> text2;
                    if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPattern2Id, IID_PPV_ARGS(&text2))) && text2) {
                        BOOL active = FALSE;
                        if (SUCCEEDED(text2->GetCaretRange(&active, &caret)) && active && caret) {
                            text2.As(&pattern);
                            break;
                        }
                    }
                    ComPtr<IUIAutomationTextPattern> text1;
                    if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&text1))) && text1) {
                        ComPtr<IUIAutomationTextRangeArray> ranges;
                        int length = 0, distance = 1;
                        if (SUCCEEDED(text1->GetSelection(&ranges)) && ranges && SUCCEEDED(ranges->get_Length(&length)) && length == 1 &&
                            SUCCEEDED(ranges->GetElement(0, &caret)) && caret &&
                            SUCCEEDED(caret->CompareEndpoints(TextPatternRangeEndpoint_Start, caret.Get(), TextPatternRangeEndpoint_End, &distance)) &&
                            distance == 0) {
                            pattern = text1;
                            break;
                        }
                    }
                    caret.Reset();
                    ComPtr<IUIAutomationElement> parent;
                    if (FAILED(walker->GetParentElement(element.Get(), &parent))) break;
                    element = parent;
                }
            }
            if (pattern && caret) break;
            // Browsers build their accessibility tree lazily after the first client query.
            // Retry only discovery, without selecting, copying or replaying a conversion.
            if (nowMs() - discoveryStart >= 1000) break;
            pumpingWait(50, nullptr);
        } while (nowMs() - discoveryStart < 1000);
        if (!pattern || !caret) return false;
        failure = L"could not read text before the accessible caret";
        ComPtr<IUIAutomationTextRange> prefix;
        int moved = 0;
        if (FAILED(caret->Clone(&prefix)) ||
            FAILED(prefix->MoveEndpointByUnit(TextPatternRangeEndpoint_Start, TextUnit_Character, -4096, &moved))) return false;
        auto text = rangeText(prefix.Get());
        if (!text) return false;
        failure = L"no last word on the current line";
        size_t at = lastWordStart(*text);
        if (at == std::wstring::npos || (at == 0 && moved == -4096)) return false;
        expected = text->substr(at);
        failure = L"could not build an exact word range ending at the caret";
        int characters = static_cast<int>(unicode::graphemeCount(expected));
        int adjusted = 0;
        if (FAILED(caret->Clone(&word)) ||
            FAILED(word->MoveEndpointByUnit(TextPatternRangeEndpoint_Start, TextUnit_Character, -characters, &adjusted))) return false;
        auto actual = rangeText(word.Get());
        if (actual != expected) {
            detail = L"word range mismatch: expected " + decimal(expected.size()) + L" units, actual " +
                     decimal(actual ? actual->size() : 0);
            return false;
        }
        return focused();
    }

    Foreground foreground;
    ULONGLONG inputBefore;
    bool native = false, scintilla = false, selected = false;
    DWORD wordStart = 0, caretPosition = 0;
    DWORD originalStart = 0, originalEnd = 0;
    std::wstring expected;
    std::wstring detail;
    const wchar_t* failure = L"no last word at the caret";
    HRESULT apartment = E_FAIL;
    ComPtr<IUIAutomation2> automation;
    ComPtr<IUIAutomationElement> focusedElement;
    ComPtr<IUIAutomationTextPattern> pattern;
    ComPtr<IUIAutomationTextRange> caret, word;
};

WordSelection::WordSelection(const Foreground& foreground) : state_(std::make_unique<State>(foreground)) {}
WordSelection::~WordSelection() {
    if (state_->selected && state_->selectedRangeMatches()) {
        if (state_->native) state_->setNativeRange(state_->originalStart, state_->originalEnd);
        else state_->caret->Select();
    }
}
bool WordSelection::prepare() {
    if (state_->foreground.focusClass == L"Edit" || state_->foreground.focusClass == L"Scintilla" ||
        _wcsnicmp(state_->foreground.focusClass.c_str(), L"RichEdit", 8) == 0) return state_->prepareNative();
    return state_->prepareAutomation();
}
bool WordSelection::select() {
    if (!state_->focused()) return false;
    state_->selected = state_->native ? state_->setNativeRange(state_->wordStart, state_->caretPosition) : SUCCEEDED(state_->word->Select());
    if (!state_->selected) return false;
    ULONGLONG start = nowMs();
    do {
        if (state_->selectedRangeMatches()) return true;
        if (state_->native || !state_->focused()) return false;
        // Browser accessibility selection updates can arrive asynchronously from the renderer.
        pumpingWait(10, nullptr);
    } while (nowMs() - start < 250);
    return false;
}
bool WordSelection::unchanged() const { return state_->selectedRangeMatches(); }
const std::wstring& WordSelection::text() const { return state_->expected; }
const wchar_t* WordSelection::failure() const { return state_->detail.empty() ? state_->failure : state_->detail.c_str(); }
void WordSelection::committed() { state_->selected = false; }

}  // namespace klats::app
