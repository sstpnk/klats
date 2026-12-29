// Real-desktop regression against a running Klats, using only this process's Edit/RichEdit
// fixtures. Takes keyboard focus. Pass --baseline for the original Win+Alt shortcuts and
// memory measurements, without checking new features. No user documents are opened.
#include "app/clipboard.h"
#include "app/common.h"
#include "core/last_word.h"
#include <windows.h>
#include <psapi.h>
#include <richedit.h>
#include <shellapi.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {
HWND top, edit;
HWND owner;
DWORD appProcess;
int failures = 0;
bool baseline = false;
bool benchmark = false;
UINT markerFormat;
UINT delayedFormat;
bool watchSelection = false;
DWORD largestSelection = 0;
HWND browserFixture = nullptr;

BOOL CALLBACK findBrowserFixture(HWND window, LPARAM) {
    wchar_t title[256]{};
    GetWindowTextW(window, title, 256);
    if (IsWindowVisible(window) && std::wstring_view(title).starts_with(L"Klats browser regression")) {
        browserFixture = window;
        return FALSE;
    }
    return TRUE;
}


struct Scenario {
    const wchar_t* input;
    const wchar_t* expected;
    bool selected;
    WORD key;
    bool shift;
    HKL layout;
    size_t caret = std::wstring::npos;
    DWORD holdShiftMs = 0;
    bool releaseShiftFirst = false;
};

LRESULT CALLBACK editProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto original = reinterpret_cast<WNDPROC>(GetPropW(window, L"KlatsOriginalProc"));
    LRESULT result = CallWindowProcW(original, window, message, wParam, lParam);
    if (watchSelection && message != EM_GETSEL && message != WM_DESTROY && message != WM_NCDESTROY) {
        DWORD start = 0, end = 0;
        SendMessageW(window, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        if (end >= start && end - start > largestSelection) largestSelection = end - start;
    }
    return result;
}

void report(bool ok, const char* message) {
    std::printf("%s %s\n", ok ? "ok" : "FAIL", message);
    std::fflush(stdout);
    if (!ok) ++failures;
}

void pump(DWORD ms) {
    ULONGLONG until = GetTickCount64() + ms;
    do {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(5);
    } while (GetTickCount64() < until);
}

INPUT key(WORD vk, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (vk == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    return input;
}

void tap(WORD vk, bool shift = false, DWORD holdShiftMs = 0, bool releaseShiftFirst = false) {
    std::vector<INPUT> inputs;
    if (baseline) {
        inputs.push_back(key(VK_LWIN, true));
        inputs.push_back(key(VK_LMENU, true));
        if (vk == VK_SCROLL) {
            inputs.push_back(key('Z', true));
            inputs.push_back(key('Z', false));
        }
        inputs.push_back(key(VK_LMENU, false));
        inputs.push_back(key(VK_LWIN, false));
    } else {
        if (shift) inputs.push_back(key(VK_LSHIFT, true));
        inputs.push_back(key(vk, true));
        if (shift && holdShiftMs) {
            if (!releaseShiftFirst) inputs.push_back(key(vk, false));
            report(SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) == inputs.size(), "held hotkey press accepted");
            inputs.clear();
            pump(holdShiftMs);
        }
        if (shift && releaseShiftFirst) inputs.push_back(key(VK_LSHIFT, false));
        if (!holdShiftMs || releaseShiftFirst) inputs.push_back(key(vk, false));
        if (shift && !releaseShiftFirst) inputs.push_back(key(VK_LSHIFT, false));
    }
    report(SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) == inputs.size(), "SendInput accepted");
}

std::wstring text() {
    int count = GetWindowTextLengthW(edit);
    std::wstring result(static_cast<size_t>(count) + 1, L'\0');
    GetWindowTextW(edit, result.data(), count + 1);
    result.resize(static_cast<size_t>(count));
    return result;
}

void memory(const char* stage) {
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, appProcess);
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof counters;
    if (process && GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof counters)) {
        HMODULE modules[256];
        DWORD bytes = 0;
        bool icu = false, gdiplus = false;
        if (EnumProcessModules(process, modules, sizeof modules, &bytes)) {
            for (size_t i = 0; i < bytes / sizeof(HMODULE) && i < std::size(modules); ++i) {
                wchar_t name[MAX_PATH];
                if (GetModuleBaseNameW(process, modules[i], name, MAX_PATH)) {
                    icu |= _wcsicmp(name, L"icu.dll") == 0;
                    gdiplus |= _wcsicmp(name, L"gdiplus.dll") == 0;
                }
            }
        }
        std::printf("MEM %s ws=%zu private=%zu modules=%lu icu=%d gdiplus=%d\n", stage,
                    counters.WorkingSetSize, counters.PrivateUsage, bytes / static_cast<DWORD>(sizeof(HMODULE)), icu, gdiplus);
        std::fflush(stdout);

    }
    if (process) CloseHandle(process);
}

void focusEditor() {
    for (int attempt = 0; attempt < 3; ++attempt) {
        DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD ownThread = GetCurrentThreadId();
        if (foregroundThread != ownThread) AttachThreadInput(ownThread, foregroundThread, TRUE);
        ShowWindow(top, SW_RESTORE);
        SetForegroundWindow(top);
        BringWindowToTop(top);
        SetFocus(edit);
        if (foregroundThread != ownThread) AttachThreadInput(ownThread, foregroundThread, FALSE);
        pump(100);
        if (GetForegroundWindow() == top && GetFocus() == edit) break;
    }
}

void run(const Scenario& s, const char* label) {
    if (!GetPropW(edit, L"KlatsOriginalProc")) {
        auto original = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(editProc)));
        SetPropW(edit, L"KlatsOriginalProc", reinterpret_cast<HANDLE>(original));
    }
    SetWindowTextW(edit, s.input);
    ActivateKeyboardLayout(s.layout, 0);
    focusEditor();
    size_t caret = s.caret == std::wstring::npos ? wcslen(s.input) : s.caret;
    SendMessageW(edit, EM_SETSEL, s.selected ? 0 : caret, s.selected ? -1 : static_cast<LPARAM>(caret));
    pump(150);
    bool focused = GetForegroundWindow() == top && GetFocus() == edit;
    report(focused, "fixture has keyboard focus");
    if (!focused) return;
    watchSelection = !baseline && !s.selected && s.key == VK_PAUSE && !s.shift;
    largestSelection = 0;
    tap(s.key, s.shift, s.holdShiftMs, s.releaseShiftFirst);
    for (int i = 0; i < 30; ++i) {
        pump(100);
        if (text() == s.expected && i >= 4) break;
    }
    pump(400);
    if (watchSelection) {
        auto prefix = std::wstring_view(s.input).substr(0, caret);
        size_t start = klats::lastWordStart(prefix);
        size_t limit = start == std::wstring::npos ? 0 : prefix.size() - start;
        report(largestSelection <= limit, "Pause never selects the preceding sentence or line");
    }
    watchSelection = false;
    report(text() == s.expected, label);
    if (text() != s.expected) {
        DWORD start = 0, end = 0;
        SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        std::printf("  selection %lu:%lu; UTF16:", start, end);
        for (auto c : text().substr(0, 100)) std::printf(" %04X", static_cast<unsigned>(c));
        std::printf("\n");
    }
    bool intact = false;
    if (OpenClipboard(top)) {
        auto* marker = static_cast<const DWORD*>(GlobalLock(GetClipboardData(markerFormat)));
        auto* value = static_cast<const wchar_t*>(GlobalLock(GetClipboardData(CF_UNICODETEXT)));
        intact = marker && *marker == 0x1234ABCD && value && std::wstring_view(value) == L"Klats clipboard sentinel";
        if (marker) GlobalUnlock(GetClipboardData(markerFormat));
        if (value) GlobalUnlock(GetClipboardData(CF_UNICODETEXT));
        CloseClipboard();
    }
    report(intact, "clipboard text and custom binary format restored");
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_RENDERFORMAT && delayedFormat && wParam == delayedFormat) {
        Sleep(450);
        HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
        *static_cast<DWORD*>(GlobalLock(data)) = 0x11223344;
        GlobalUnlock(data);
        SetClipboardData(delayedFormat, data);
        return 0;
    }
    if (message == WM_CLOSE) return 0;
    return DefWindowProcW(window, message, wParam, lParam);
}

BOOL CALLBACK findDialog(HWND window, LPARAM value) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == appProcess && GetDlgItem(window, static_cast<int>(value))) {
        owner = window;
        return FALSE;
    }
    return TRUE;
}

void settings() {
    HWND tray = FindWindowW(L"KlatsTrayOwner", nullptr);
    AllowSetForegroundWindow(appProcess);
    PostMessageW(tray, RegisterWindowMessageW(L"Klats.ShowSettings"), 0, 0);
    pump(350);
    owner = nullptr;
    EnumWindows(findDialog, 1061);
    report(owner != nullptr, "settings expose last-word recorder");
    if (!owner) return;
    HWND dialog = owner;
    report(GetDlgItem(dialog, 1060) != nullptr, "last-word label exists");
    HWND label = GetDlgItem(dialog, 1060);
    wchar_t caption[128]{};
    GetWindowTextW(label, caption, 128);
    RECT bounds{};
    GetClientRect(label, &bounds);
    HDC dc = GetDC(label);
    auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(label, WM_GETFONT, 0, 0)));
    RECT measured = bounds;
    DrawTextW(dc, caption, -1, &measured, DT_CALCRECT | DT_WORDBREAK);
    SelectObject(dc, old);
    ReleaseDC(label, dc);
    report(measured.bottom <= bounds.bottom, "last-word label fits its settings row");
    // Bare Pause can be recorded, persisted, and reset. Conflicts with the other actions fail.
    SendMessageW(GetDlgItem(dialog, 1061), BM_CLICK, 0, 0);
    pump(100);
    std::vector<INPUT> f12 = {key(VK_F12, true), key(VK_F12, false)};
    SendInput(2, f12.data(), sizeof(INPUT));
    pump(150);
    DWORD saved = 0, size = sizeof saved;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Klats", L"LastWordHotkey", RRF_RT_REG_DWORD, nullptr, &saved, &size);
    report(saved == VK_F12, "last-word shortcut persists F12");
    SendMessageW(GetDlgItem(dialog, 1062), BM_CLICK, 0, 0);
    pump(150);
    size = sizeof saved;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Klats", L"LastWordHotkey", RRF_RT_REG_DWORD, nullptr, &saved, &size);
    report(saved == VK_PAUSE, "last-word reset persists bare Pause");
    SendMessageW(GetDlgItem(dialog, 1061), BM_CLICK, 0, 0);
    pump(100);
    tap(VK_PAUSE, true);
    pump(100);
    wchar_t error[256]{};
    GetDlgItemTextW(dialog, 1008, error, 256);
    report(wcslen(error) != 0, "duplicate hotkey is rejected");
    PostMessageW(dialog, WM_CLOSE, 0, 0);
    pump(150);
}

void snapshotLimit() {
    constexpr SIZE_T size = 33 * 1024 * 1024;
    bool published = false;
    // Clipboard observers may briefly open it after the preceding restoration.
    ULONGLONG until = GetTickCount64() + 500;
    bool opened = false;
    do {
        opened = OpenClipboard(top) != FALSE;
        if (!opened) pump(5);
    } while (!opened && GetTickCount64() < until);
    if (opened) {
        EmptyClipboard();
        for (auto name : {L"KlatsSmokeLargeA", L"KlatsSmokeLargeB"}) {
            HGLOBAL bytes = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
            if (bytes && !SetClipboardData(RegisterClipboardFormatW(name), bytes)) GlobalFree(bytes);
        }
        published = CountClipboardFormats() == 2;
        CloseClipboard();
    }
    report(published, "oversized clipboard fixture published");
    if (!published) return;
    DWORD sequence = GetClipboardSequenceNumber();
    klats::app::ClipboardSnapshot::Failure failure;
    auto snapshot = klats::app::ClipboardSnapshot::take(top, nullptr, &failure);
    report(!snapshot && failure == klats::app::ClipboardSnapshot::Failure::TooLarge,
           "aggregate clipboard snapshot is capped at 64 MiB");
    report(GetClipboardSequenceNumber() == sequence, "oversized clipboard rejection leaves source unchanged");
}

void delayedSnapshot() {
    delayedFormat = RegisterClipboardFormatW(L"KlatsSmokeDelayed");
    if (!OpenClipboard(top)) { report(false, "delayed clipboard fixture opened"); return; }
    EmptyClipboard();
    SetClipboardData(delayedFormat, nullptr);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD));
    SetClipboardData(markerFormat, data);
    CloseClipboard();
    klats::app::ClipboardSnapshot::Failure failure;
    auto snapshot = klats::app::ClipboardSnapshot::take(top, nullptr, &failure);
    report(snapshot && snapshot->formatCount() == 2, "clipboard snapshot tolerates 450 ms delayed rendering");
    if (snapshot) {
        snapshot->restore(top, std::nullopt);
        if (OpenClipboard(top)) {
            auto* value = static_cast<DWORD*>(GlobalLock(GetClipboardData(delayedFormat)));
            report(value && *value == 0x11223344, "delayed clipboard data survives restoration");
            if (value) GlobalUnlock(GetClipboardData(delayedFormat));
            CloseClipboard();
        } else report(false, "restored delayed clipboard opened");
    }
    delayedFormat = 0;
}

void pendingCancellation(HKL english) {
    HWND other = CreateWindowW(L"Edit", L"ghbdtn", WS_CHILD | WS_VISIBLE, 10, 255, 400, 20, top, nullptr, GetModuleHandleW(nullptr), nullptr);
    for (bool changeFocus : {false, true}) {
        SetWindowTextW(edit, L"ghbdtn");
        ActivateKeyboardLayout(english, 0);
        focusEditor();
        SendMessageW(edit, EM_SETSEL, 0, -1);
        pump(150);
        bool focused = GetForegroundWindow() == top && GetFocus() == edit;
        report(focused, "pending-hotkey fixture has focus");
        if (!focused) break;
        INPUT down[] = {key(VK_LSHIFT, true), key(VK_PAUSE, true), key(VK_PAUSE, false)};
        SendInput(3, down, sizeof(INPUT));
        pump(100);
        if (changeFocus) {
            SetFocus(other);
            SendMessageW(other, EM_SETSEL, 0, -1);
        } else {
            INPUT arrow[] = {key(VK_LEFT, true), key(VK_LEFT, false)};
            SendInput(2, arrow, sizeof(INPUT));
        }
        auto release = key(VK_LSHIFT, false);
        SendInput(1, &release, sizeof(INPUT));
        pump(1000);
        report(text() == L"ghbdtn", changeFocus ? "pending shortcut cancels when focus moves" : "pending shortcut cancels after other keyboard input");
        wchar_t value[32]{};
        GetWindowTextW(other, value, 32);
        report(std::wstring_view(value) == L"ghbdtn", "pending shortcut never converts the new field");
    }
    DestroyWindow(other);
}

struct NotepadFixture { DWORD process; HWND window = nullptr, editor = nullptr; };
BOOL CALLBACK findNotepadWindow(HWND window, LPARAM parameter) {
    auto& fixture = *reinterpret_cast<NotepadFixture*>(parameter);
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == fixture.process && IsWindowVisible(window) && !GetWindow(window, GW_OWNER)) {
        fixture.window = window;
        return FALSE;
    }
    return TRUE;
}
BOOL CALLBACK findScintilla(HWND window, LPARAM parameter) {
    wchar_t name[64]{};
    GetClassNameW(window, name, 64);
    if (IsWindowVisible(window) && std::wstring_view(name) == L"Scintilla") {
        reinterpret_cast<NotepadFixture*>(parameter)->editor = window;
        return FALSE;
    }
    return TRUE;
}

void notepadPlusPlus(HKL english) {
    const wchar_t* program = L"C:\\Program Files\\Notepad++\\notepad++.exe";
    if (GetFileAttributesW(program) == INVALID_FILE_ATTRIBUTES) {
        std::printf("SKIP Notepad++ is not installed\n");
        return;
    }
    wchar_t own[32768];
    GetModuleFileNameW(nullptr, own, static_cast<DWORD>(std::size(own)));
    std::wstring folder = own;
    folder.resize(folder.find_last_of(L'\\') + 1);
    std::wstring file = folder + L"Klats-scintilla-fixture.txt", profile = folder + L"Klats-npp-profile";
    CreateDirectoryW(profile.c_str(), nullptr);
    std::wstring prefix;
    for (int i = 0; i < 80; ++i) prefix += L"предыдущее слово ";
    std::string input = klats::app::utf8(prefix + L",kjr   "), expected = klats::app::utf8(prefix + L"блок   ");
    HANDLE fixtureFile = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fixtureFile == INVALID_HANDLE_VALUE) { report(false, "Notepad++ fixture file created"); return; }
    std::string utf8File = "\xEF\xBB\xBF" + input;
    DWORD written = 0;
    WriteFile(fixtureFile, utf8File.data(), static_cast<DWORD>(utf8File.size()), &written, nullptr);
    CloseHandle(fixtureFile);
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION process{};
    std::wstring command = L"\"" + std::wstring(program) + L"\" -multiInst -nosession -noPlugin -settingsDir=\"" + profile + L"\" \"" + file + L"\"";
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        report(false, "isolated Notepad++ started");
        DeleteFileW(file.c_str());
        return;
    }
    WaitForInputIdle(process.hProcess, 5000);
    NotepadFixture fixture{process.dwProcessId};
    for (int i = 0; i < 50 && !fixture.window; ++i) {
        EnumWindows(findNotepadWindow, reinterpret_cast<LPARAM>(&fixture));
        pump(50);
    }
    if (fixture.window) EnumChildWindows(fixture.window, findScintilla, reinterpret_cast<LPARAM>(&fixture));
    report(fixture.editor != nullptr, "isolated Notepad++ exposes Scintilla");
    if (fixture.editor) {
        DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), ownThread = GetCurrentThreadId();
        if (foregroundThread != ownThread) AttachThreadInput(ownThread, foregroundThread, TRUE);
        SetForegroundWindow(fixture.window);
        if (foregroundThread != ownThread) AttachThreadInput(ownThread, foregroundThread, FALSE);
        SendMessageW(fixture.editor, 2400 /* SCI_GRABFOCUS */, 0, 0);
        PostMessageW(fixture.window, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(english));
        SendMessageW(fixture.editor, 2025 /* SCI_GOTOPOS */, input.size(), 0);
        pump(250);
        for (const auto& wanted : {expected, input}) {
            if (GetForegroundWindow() != fixture.window) { report(false, "Notepad++ fixture has focus"); break; }
            tap(VK_PAUSE);
            size_t maximum = 0;
            for (int i = 0; i < 150; ++i) {
                pump(10);
                auto caret = SendMessageW(fixture.editor, 2008, 0, 0), anchor = SendMessageW(fixture.editor, 2009, 0, 0);
                size_t selected = static_cast<size_t>(caret >= anchor ? caret - anchor : anchor - caret);
                if (selected > maximum) maximum = selected;
            }
            LRESULT length = SendMessageW(fixture.editor, 2183 /* SCI_GETTEXTLENGTH */, 0, 0);
            std::string actual;
            for (LRESULT i = 0; i < length && i < 8192; ++i) actual += static_cast<char>(SendMessageW(fixture.editor, 2007, i, 0));
            report(actual == wanted, "Notepad++ last word round-trip after a long sentence");
            report(maximum <= 11, "Notepad++ never selects the preceding line");
        }
    }
    // Only the isolated instance created above, with a disposable file and settings directory.
    TerminateProcess(process.hProcess, 0);
    WaitForSingleObject(process.hProcess, 3000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DeleteFileW(file.c_str());
}

void secondPortableInstance() {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, appProcess);
    wchar_t source[32768], own[32768];
    DWORD length = static_cast<DWORD>(std::size(source));
    bool found = process && QueryFullProcessImageNameW(process, 0, source, &length);
    if (process) CloseHandle(process);
    GetModuleFileNameW(nullptr, own, static_cast<DWORD>(std::size(own)));
    std::wstring destination = own;
    destination.resize(destination.find_last_of(L'\\') + 1);
    destination += L"Klats-0.1.2s-windows-x64.exe";
    if (!found || !CopyFileW(source, destination.c_str(), FALSE)) {
        report(false, "portable second-instance fixture copied");
        return;
    }
    STARTUPINFOW startup{sizeof startup};
    PROCESS_INFORMATION child{};
    std::wstring command = L"\"" + destination + L"\"";
    bool created = CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child);
    report(created, "versioned portable EXE launched");
    if (created) {
        bool exited = WaitForSingleObject(child.hProcess, 5000) == WAIT_OBJECT_0;
        report(exited, "versioned portable EXE reuses the running instance");
        if (!exited) {
            // This process was created solely by the fixture; it owns no user data.
            TerminateProcess(child.hProcess, 1);
            WaitForSingleObject(child.hProcess, 2000);
        }
        CloseHandle(child.hProcess);
        CloseHandle(child.hThread);
    }
    DeleteFileW(destination.c_str());
    pump(150);
    settings();
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    std::wstring_view mode = argc > 1 ? argv[1] : L"";
    baseline = mode == L"--baseline" || mode == L"--benchmark-baseline";
    benchmark = mode == L"--benchmark" || mode == L"--benchmark-baseline";
    if (mode == L"--browser-pause") {
        EnumWindows(findBrowserFixture, 0);
        if (!browserFixture) return 2;
        MSG queue;
        PeekMessageW(&queue, nullptr, 0, 0, PM_NOREMOVE);
        DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD own = GetCurrentThreadId();
        if (foregroundThread != own) AttachThreadInput(own, foregroundThread, TRUE);
        SetForegroundWindow(browserFixture);
        BringWindowToTop(browserFixture);
        if (foregroundThread != own) AttachThreadInput(own, foregroundThread, FALSE);
        if (GetForegroundWindow() != browserFixture) return 3;
        tap(VK_PAUSE);
        return failures ? 1 : 0;
    }
    HWND tray = FindWindowW(L"KlatsTrayOwner", nullptr);
    if (mode == L"--running-path") {
        if (!tray) return 0;
        DWORD pid = 0;
        GetWindowThreadProcessId(tray, &pid);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        wchar_t path[32768];
        DWORD size = static_cast<DWORD>(std::size(path));
        bool read = process && QueryFullProcessImageNameW(process, 0, path, &size);
        if (process) CloseHandle(process);
        if (!read) return 2;
        std::printf("%s\n", klats::app::utf8(std::wstring_view(path, size)).c_str());
        return 0;
    }
    if (argc > 1 && std::wstring_view(argv[1]) == L"--close-app") {
        if (!tray) return 0;
        DWORD pid = 0;
        GetWindowThreadProcessId(tray, &pid);
        HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
        PostMessageW(tray, WM_CLOSE, 0, 0);
        bool stopped = process && WaitForSingleObject(process, 10000) == WAIT_OBJECT_0;
        if (process) CloseHandle(process);
        return stopped ? 0 : 1;
    }
    if (!tray) return 2;
    GetWindowThreadProcessId(tray, &appProcess);
    std::printf("Klats PID=%lu\n", appProcess);
    HMODULE rich = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HKL english = LoadKeyboardLayoutW(L"00000409", 0);
    HKL russian = LoadKeyboardLayoutW(L"00000419", 0);
    HWND original = GetForegroundWindow();
    WNDCLASSW cls{};
    cls.lpfnWndProc = windowProc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"KlatsSmokeFixture";
    RegisterClassW(&cls);
    top = CreateWindowW(cls.lpszClassName, L"Klats regression fixture", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                        40, 40, 750, 300, nullptr, nullptr, cls.hInstance, nullptr);
    klats::app::ClipboardSnapshot::Failure failure;
    auto clipboard = klats::app::ClipboardSnapshot::take(top, nullptr, &failure);
    if (!clipboard) {
        std::printf("Cannot preserve clipboard; tests cancelled\n");
        DestroyWindow(top);
        return 2;
    }
    markerFormat = RegisterClipboardFormatW(L"KlatsSmokeMarker");
    if (OpenClipboard(top)) {
        EmptyClipboard();
        HGLOBAL marker = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
        *static_cast<DWORD*>(GlobalLock(marker)) = 0x1234ABCD;
        GlobalUnlock(marker);
        SetClipboardData(markerFormat, marker);
        constexpr wchar_t sentinel[] = L"Klats clipboard sentinel";
        HGLOBAL value = GlobalAlloc(GMEM_MOVEABLE, sizeof sentinel);
        memcpy(GlobalLock(value), sentinel, sizeof sentinel);
        GlobalUnlock(value);
        SetClipboardData(CF_UNICODETEXT, value);
        CloseClipboard();
    }
    memory("startup");
    if (benchmark) {
        edit = CreateWindowW(MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE, 10, 10, 710, 240,
                             top, nullptr, cls.hInstance, nullptr);
        for (int i = 0; i < 10; ++i)
            run({L",kjr  ", L"блок  ", true, VK_PAUSE, true, english}, "benchmark EN/RU selection");
        memory("benchmark-EN-RU");
        run({L"🙂 ghbdtn", L"🙂 привет", true, VK_PAUSE, true, english}, "benchmark Unicode selection");
        for (int i = 0; i < 10; ++i)
            run({L",kjr  ", L"блок  ", true, VK_PAUSE, true, english}, "benchmark repeated selection");
        memory("benchmark-repeated");
        pump(5000);
        memory("benchmark-idle-5s");
    } else {
    for (const wchar_t* klass : {L"Edit", MSFTEDIT_CLASS}) {
        edit = CreateWindowExW(0, klass, L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL,
                               10, 10, 710, 240, top, nullptr, cls.hInstance, nullptr);
        run({L"ghbdtn", L"привет", true, VK_PAUSE, true, english}, "selection EN to RU");
        run({L"руддщ", L"hello", true, VK_PAUSE, true, russian}, "selection RU to EN");
        run({L"пРИВЕТ", L"Привет", true, VK_SCROLL, true, english}, "case shortcut");
        if (!baseline) {
            for (HKL layout : {english, russian}) {
                run({L"тест ,kjr ", L"ntcn блок ", true, VK_PAUSE, true, layout}, "mixed selection in both layouts");
            }
            for (auto spaces : {L"", L" ", L"   ", L"\t"}) {
                std::wstring input = std::wstring(L"тест ,kjr") + spaces;
                std::wstring expected = std::wstring(L"тест блок") + spaces;
                run({input.c_str(), expected.c_str(), false, VK_PAUSE, false, english}, "Pause changes last word and keeps whitespace");
            }
            run({L"   ", L"   ", false, VK_PAUSE, false, english}, "whitespace-only line stays unchanged");
            run({L"", L"", false, VK_PAUSE, false, english}, "empty field stays unchanged");
            run({L"ghbdtn", L"ghbdtn", false, VK_PAUSE, true, english}, "selection shortcut with no selection is inert");
            run({L"строка\r\nтест ,kjr  ", L"строка\r\nтест блок  ", false, VK_PAUSE, false, english}, "Pause leaves preceding lines unchanged");
            run({L"ghbdtn   ", L"привет   ", false, VK_PAUSE, false, russian}, "Pause also works with RU active");
            run({L"тест ,kjr   хвост", L"тест блок   хвост", false, VK_PAUSE, false, english, 12}, "Pause respects a caret inside the sentence");
            run({L"ghbdtn", L"привет", true, VK_PAUSE, true, english, std::wstring::npos, 900}, "selection layout survives Shift held beyond 600 ms");
            run({L"Тест", L"тЕСТ", true, VK_SCROLL, true, russian, std::wstring::npos, 1400}, "selection case survives a slow Shift release");
            run({L"ghbdtn", L"привет", true, VK_PAUSE, true, english, std::wstring::npos, 900, true}, "selection layout works when Shift is released before Pause");
            std::wstring longInput;
            for (int i = 0; i < 160; ++i) longInput += L"предыдущее слово ";
            std::wstring longExpected = longInput + L"блок   ";
            longInput += L",kjr   ";
            run({longInput.c_str(), longExpected.c_str(), false, VK_PAUSE, false, english}, "Pause works after a long wrapped sentence");
        }
        DestroyWindow(edit);
        memory("after-EN-RU");
        if (!baseline) settings();
    }
    edit = CreateWindowW(L"Edit", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE, 10, 10, 710, 240, top, nullptr, cls.hInstance, nullptr);
    run({L"🙂 ghbdtn", L"🙂 привет", true, VK_PAUSE, true, english}, "Unicode fallback preserves emoji");
    memory("after-Unicode");
    if (!baseline) {
        run({L"🙂 ,kjr  ", L"🙂 блок  ", false, VK_PAUSE, false, english}, "Pause preserves preceding emoji");
        run({L"ghbdtn\r\nvbh", L"привет\r\nмир", true, VK_PAUSE, true, english}, "CRLF is preserved");
        for (int i = 0; i < 10; ++i) {
            run({L",kjr  ", L"блок  ", false, VK_PAUSE, false, english}, "repeated Pause conversion");
        }
        pump(1000);
        memory("after-repeated-conversions");
    }
    }
    if (!benchmark && !baseline) {
        pendingCancellation(english);
        secondPortableInstance();
        notepadPlusPlus(english);
        delayedSnapshot();
        snapshotLimit();
    }
    clipboard->restore(top, std::nullopt);
    DestroyWindow(top);
    if (original && IsWindow(original)) SetForegroundWindow(original);
    if (rich) FreeLibrary(rich);
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
