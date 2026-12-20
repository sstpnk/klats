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

Pause changes only the last whitespace-delimited word on the current line, keeping trailing spaces/tabs and the preceding text. No manual selection or keystroke history is needed. It temporarily selects the line prefix, narrows the selection to the word and trailing whitespace, then verifies it by copying again before replacing it. Editors with incompatible navigation are left unchanged. It does not search across newlines; wrapped-line behavior follows the editor's Home key.

## Settings and updates

Settings live in `HKCU\Software\Klats`; the log is `%LOCALAPPDATA%\Klats`. The log contains no text. Optional update checks use only this fork's GitHub releases. To update, quit Klats, replace the EXE, then restart it. Enable startup at login in settings; keep the EXE at the same path afterwards.

## Limits

The target editor must support copy/paste and Shift+Home / Shift+arrow navigation. Terminals, remote desktops, games and elevated windows are unsupported. Replacement inserts plain text; Ctrl+Z undoes it. Clipboard snapshots temporarily consume memory proportional to the clipboard data, with oversized formats rejected.

## Build and verification

Install Visual Studio Build Tools 2022 with C++, Windows SDK, CMake 3.25+ and Ninja, then:

```powershell
git clone https://github.com/sstpnk/klats.git
cd klats\windows
.\build.ps1
```

The script builds `windows\build\release\Klats.exe` and runs core tests. Run `windows\tests\e2e\run.ps1` for desktop regression: it temporarily closes Klats, isolates shortcut settings, exercises its own Edit/RichEdit fields and restores the previous app, settings and clipboard. Do not type or switch windows during the test. Use `-Benchmark` for a fixed memory workload and `-BaselineExe` to compare an original build.

[Memory measurements and Rust assessment](docs/windows/PERFORMANCE.md).

Inherited macOS and website sources are retained for history and are outside this fork's supported Windows build.

## License

[MIT](LICENSE). Original copyright notices are retained.
