# История версий

## Windows 0.1.2s — 20 December 2026

Updated portable build:

- Modified shortcuts run after their modifiers are released, avoiding the former 600 ms timeout. Other input or a different focused field cancels the pending action.
- Last-word discovery briefly retries while a browser's accessibility tree becomes ready. Clipboard snapshots allow one second for delayed formats, with the same 64 MiB limit.
- Last-word conversion reads caret context through native editor APIs or UI Automation. It selects only the word and trailing whitespace, without flashing the entire line.
- Fixed last-word conversion in long, soft-wrapped browser-editor sentences; added isolated Chromium textarea/contenteditable regression.
- Edit/RichEdit and Notepad++/Scintilla use exact editor positions; no keyboard navigation is needed to find the word.
- Keyboard-shortcut labels share the same vertical alignment. Selection actions explicitly say selected text.
- Desktop-test cleanup restores a running versioned portable EXE as well as Klats.exe.


Initial release changes:

- Default shortcuts: Shift+Pause for selection layout, Shift+Scroll Lock for selection case.
- Configurable Pause shortcut converts the last word before the caret and preserves trailing whitespace.
- Mixed-alphabet selections convert in both directions in one operation.
- Smaller portable EXE, delayed Unicode/network dependencies, shorter graphics lifetime and idle heap-cache reclamation.
- Aggregate clipboard snapshot budget and desktop Edit/RichEdit regression coverage.
- Windows-only fork links now point to sstpnk/klats; promotional links removed.
- Single EXE distribution; no installer. See docs/windows/PERFORMANCE.md for measurements and the Rust assessment.


## 0.2.0 — 2 октября 2026

- Исправлено: Клац 0.1.0 не запускался на macOS 13 и 14 («Не удается открыть программу»). Новый Swift вставлял вызов функции, которая есть только в macOS 15 и новее. Теперь своя копия лежит внутри приложения.
- При запуске Клац один раз спрашивает у GitHub номер последней версии и, если вышла новая, предлагает её скачать. Ваш текст Клац никуда не отправляет, а проверка выключается в настройках: «Проверять обновления при запуске».
- Работает на macOS 12 Monterey, на Intel и Apple Silicon, из того же DMG.
- На macOS 12 автозапуск устроен иначе: Клац кладёт агент в `~/Library/LaunchAgents`, поэтому в «Объектах входа» его не видно, включается и выключается он в настройках Клаца. После обновления до macOS 13 и новее агент при первом запуске сам переезжает в системный список.
- Окно первого запуска на macOS 12 показывает путь к «Универсальному доступу», как он называется там, и подсказку про замок.
- Путь к «Универсальному доступу» в окне первого запуска переведён на английский.
- В README и на сайте кнопка называется так же, как в macOS: «Все равно открыть».

## 0.1.0 — 18 сентября 2026

Первый выпуск.

- Смена раскладки выделенного текста по ⌥⌘, направление определяется по тексту, после конвертации переключается раскладка системы.
- Смена регистра выделенного по ⌥⌘Z: инвертировать или всё строчными.
- Любая пара раскладок: таблицы строятся из раскладок системы.
- Настройки: хоткеи, в том числе из одних модификаторов, пара раскладок, режим регистра, автозапуск.
- Окно первого запуска с пробой на тестовом поле.
- Пауза из меню.
- Русский и английский интерфейс.
- Универсальная сборка: Apple Silicon и Intel, macOS 13 и новее.
- Постоянная подпись: разрешение «Универсальный доступ» переживает обновления.
