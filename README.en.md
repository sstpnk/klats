# Klats for Windows

A Windows-only fork of Klats. Fix keyboard layout and letter case with configurable shortcuts. Native C++20 / Win32; no typing history, dictionaries, or text uploads.

[Download 0.1.2s](https://github.com/sstpnk/klats/releases/tag/windows-v0.1.2s) · [Русский](README.md)

## Run

Download `Klats-0.1.2s-windows-x64.exe`, put it in a permanent folder and run it. No installer or companion files. Requires Windows 10 1903+ or Windows 11, x64. The EXE has no publisher signature. Open settings or quit from the notification-area icon; starting the EXE again opens settings.

| Default shortcut | Action |
| --- | --- |
| Shift + Pause | Convert selected text layout |
| Shift + Scroll Lock | Change selected text case |
| Pause | Convert the last word before the caret |

All three shortcuts can be reassigned, disabled and reset in settings. Existing saved assignments are preserved.

Mixed selection `тест ,kjr ` becomes `ntcn блок ` with either input layout active. Characters from each alphabet swap independently; shared punctuation follows its word.

Shortcuts containing Shift, Ctrl, Alt or Win run after the modifiers are released, even when held for more than a second. Other input, a mouse click or a different focused field cancels the pending action.

Pause changes only the last whitespace-delimited word on the current line, keeping trailing spaces/tabs and the preceding text. No manual selection or keystroke history is needed. It reads the caret context through editor APIs, selects only the word and its trailing whitespace, then verifies the copied selection before replacing it. The entire line is never selected; soft wrapping no longer limits the search. It does not search across newlines.

## Settings and updates

Settings live in `HKCU\Software\Klats`; the log is `%LOCALAPPDATA%\Klats`. The log contains no text. Optional startup update checks read only [this fork's release feed](https://github.com/sstpnk/klats/releases.atom) and offer a download link to a newer Windows EXE; nothing is installed automatically. To update, quit Klats, replace the EXE, then restart it. Enable startup at login in settings; keep the EXE at the same path afterwards.

## Limits

Selection conversion needs copy/paste. Last-word conversion needs Edit/RichEdit/Scintilla APIs or an accessible caret text pattern through UI Automation; unsupported ranges are left unchanged. Terminals, remote desktops, games and elevated windows are unsupported. Replacement inserts plain text; Ctrl+Z undoes it. Clipboard snapshots temporarily consume memory proportional to the clipboard data, with oversized formats rejected.

## Build and verification

Install Visual Studio Build Tools 2022 with C++, Windows SDK, CMake 3.25+ and Ninja, then:

```powershell
git clone https://github.com/sstpnk/klats.git
cd klats\windows
.\build.ps1
```

The script builds `windows\build\release\Klats.exe` and runs core tests. Run `windows\tests\e2e\run.ps1` for desktop regression: it temporarily closes Klats, isolates shortcut settings, exercises its own Edit/RichEdit fields and an isolated Notepad++ instance if installed and restores the previous app, settings and clipboard. Do not type or switch windows during the test. Use `-Browser` for textarea/contenteditable regression on a local page in an isolated Chrome profile (Chrome and Node.js 22+ required). Use `-Benchmark` for a fixed memory workload and `-BaselineExe` to compare an original build.

[Memory measurements and Rust assessment](docs/windows/PERFORMANCE.md).

Inherited macOS and website sources are retained for history and are outside this fork's supported Windows build.

## License

[MIT](LICENSE). Original copyright notices are retained.
