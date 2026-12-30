<p align="center"><img src="docs/images/icon.png" width="96" alt="Klats"></p>

# Klats for Windows

Klats fixes the keyboard layout and letter case of selected text, and converts the last word without manual selection. This Windows-only fork uses C++20 / Win32: one portable EXE, no installer, dictionaries or typing history. Your text is never uploaded.

[Download EXE 0.1.2s](https://github.com/sstpnk/klats/releases/download/windows-v0.1.2s/Klats-0.1.2s-windows-x64.exe) · [Release and SHA-256](https://github.com/sstpnk/klats/releases/tag/windows-v0.1.2s) · [Русский](README.md)

## Quick start

1. Download `Klats-0.1.2s-windows-x64.exe` and put it in a permanent folder.
2. Run the EXE. Open its menu from the notification-area icon.
3. Select text, press **Shift + Pause**, then release Shift to convert the selection's layout.

Requires Windows 10 1903+ or Windows 11, x64. No companion DLLs or installer. The EXE has no publisher signature. Starting it again opens settings in the running instance.

## Commands and shortcuts

| Default shortcut | Command | Scope |
| --- | --- | --- |
| **Shift + Pause** | Convert selected text layout | The entire selection, including mixed Russian and English text |
| **Shift + Scroll Lock** | Change selected text case | The entire selection: invert case or make all letters lowercase, depending on settings |
| **Pause** | Convert last word layout | The last word before the caret, including trailing spaces/tabs; no manual selection required |

**Selected text.** For example, `тест ,kjr ` becomes `ntcn блок ` with either input layout active. Case conversion defaults to inversion: `пРИВЕТ` → `Привет`. Choose “All lowercase” in settings for the alternative mode.

**Last word.** In `тест ,kjr   |`, Pause produces `тест блок   |`, where `|` marks the caret. Preceding text and trailing whitespace are preserved. The search starts at the caret, including inside a sentence. Soft wrapping does not limit it; it does not cross a newline. Empty or whitespace-only lines stay unchanged. Only the word and trailing whitespace are selected, without selecting the whole line.

**Releasing keys.** Shortcuts combining a main key with Shift, Ctrl, Alt or Win run after those modifiers are released, even when held for more than a second. Other input, mouse clicks/scrolling or a different focused field cancel the pending action. This removes the former Shift + Pause / Shift + Scroll Lock cancellation when Shift stayed down longer than 600 ms.

## Settings and tray menu

All three shortcuts can be reassigned, disabled or reset in Settings:

- Click a shortcut field and enter a new combination. Esc cancels recording, Backspace or Delete disables it, and ↺ restores the default.
- Updates preserve saved assignments. Reset the corresponding field with ↺ to adopt the current default shortcuts.
- Choose a pair of system layouts if more than two are installed. Switching the active layout after conversion is optional.
- Enable startup at login and startup update checks as needed.

The tray menu also exposes all three conversion commands. “Pause” in that menu temporarily disables hotkeys; the **Pause key** converts the last word by default. Hold Shift while opening the tray menu with the mouse to reveal the log command.

## Current build and updates

The current **0.1.2s** build fixes held-Shift shortcuts, waits briefly for the last-word editor API to become ready and allows more time to read delayed clipboard formats. The EXE is **399,872 bytes**. Its [SHA-256 checksum](https://github.com/sstpnk/klats/releases/download/windows-v0.1.2s/SHA256SUMS-0.1.2s.txt) is attached to the release.

The replacement EXE retains version **0.1.2s**. If you already have 0.1.2s, download it manually: a version check cannot distinguish the old build from the replaced asset. Quit Klats through its tray menu, replace the EXE, then restart it.

Optional startup update checks read only [this fork's release feed](https://github.com/sstpnk/klats/releases.atom), look for newer Windows versions and offer an EXE download link. Nothing is installed automatically.

Settings live in `HKCU\Software\Klats`; the log is under `%LOCALAPPDATA%\Klats` and contains no converted text. “Portable” means a single EXE without installation; settings are not stored beside it. Keep the EXE at the same path after enabling autostart.

## Compatibility and limits

- Selection conversion needs copy/paste. Pause needs Edit/RichEdit/Scintilla APIs or an accessible caret text pattern through UI Automation. If the exact range cannot be verified, the operation is cancelled.
- Tested with Edit/RichEdit, Notepad++ and isolated Chromium textarea/contenteditable fields. Compatibility with every editor is not guaranteed.
- Terminals, remote desktops, games and elevated windows are unsupported.
- Replacement inserts plain text; formatting follows the editor. Ctrl+Z undoes the paste.
- The clipboard is restored unless you copied other data during conversion. Large snapshots temporarily consume memory; the aggregate snapshot limit is 64 MiB.

## Build and verification

Install Visual Studio Build Tools 2022 with C++, Windows SDK, CMake 3.25+ and Ninja. Run these commands from the repository root:

```powershell
git clone https://github.com/sstpnk/klats.git
cd klats
powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\build.ps1
```

The script builds `windows\build\release\Klats.exe` and runs core tests. The current build passed **68 core tests**, desktop Edit/RichEdit and Notepad++ regression, and **22 Chromium scenarios**, including held Shift, both key-release orders and an initial conversion before accessibility prewarming.

Desktop checks:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\tests\e2e\run.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\tests\e2e\run.ps1 -Browser
```

The runner temporarily closes Klats, isolates shortcut settings and uses its own controls, a separate Notepad++ instance if installed, or an isolated Chrome profile with a local page. `-Browser` needs Chrome and Node.js 22+. Previous settings, app and clipboard are restored afterwards. Do not type or switch windows during the run.

Fixed memory workload:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\tests\e2e\run.ps1 -Benchmark
```

Add `-BaselineExe "C:\path\to\original\Klats.exe"` to compare another build. [Memory measurements and separate Rust assessment](docs/windows/PERFORMANCE.md) · [Changelog](CHANGELOG.md).

Only Windows is supported in this fork. Inherited macOS and website sources are retained for history and excluded from the Windows build.

## License

[MIT](LICENSE). Original copyright notices are retained.
