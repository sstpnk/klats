# Windows memory and Rust assessment

Reviewed: 2026-12-20. Applies only to the Windows fork. The comparison table below records the initial 0.1.2s build; the following section describes its updated portable asset, published under the same version.

## Updated 0.1.2s: caret-based word selection

The old Shift+Home approach briefly selected a whole line and failed to narrow it reliably in Chromium-based editors. It has been removed. Edit/RichEdit controls and Scintilla expose exact native positions; other editors use UI Automation caret ranges. Preparation reads the context without selecting it. Only the last word plus its trailing whitespace is selected, and its copied text is verified before replacement. No typing history is recorded.

UI Automation is initialized only for editors that need it. Its client/range objects are released after the operation. Native editor conversions retain the lightweight path; browser accessibility can load additional Windows components, so the initial 0.1.2s table must not be interpreted as a RAM guarantee for this new path. Browser-provider calls have short connection/transaction timeouts, and unsupported or changed ranges cancel safely.

The first caret-based 0.1.2s EXE was **399,360 bytes**. After the 20-case Chromium regression and 1.5 seconds of idle time, its process used **21.70 MiB working set** and **4.25 MiB private committed memory**. This is one historical observation with update checks disabled, including both ASCII and Cyrillic conversions through UI Automation; it is not the same workload as the native-control comparison below. Chrome's own memory is excluded.

The regression checks the maximum selection size during conversion, including long soft-wrapped text and a caret in the middle of a sentence. Chromium textarea and contenteditable cases run in a separate local profile, without the user's browser data. An optional Notepad++ check uses its own process, settings directory and disposable file.

## Reliability follow-up, still 0.1.2s

The current EXE is **399,872 bytes**. Local logs identified repeated selection-conversion cancellations when Shift stayed down longer than the pipeline's 600 ms limit. Modified shortcuts now wait on the hook thread until their modifiers are released, then post one action. Other keyboard input, mouse clicks/scrolling, a different focused native field, pause, reconfiguration or a desktop reset cancel the pending action. The mouse hook exists only while a shortcut needs it.

Accessibility discovery now retries at 50 ms intervals within its existing one-second search budget to allow a browser's initially unavailable caret provider to become ready. Only read-only discovery is retried; selection/copy/paste are not replayed. A changed native focus or new typing cancels the search, and the final accessibility range and logical focus are still verified before replacement.

Clipboard snapshots allow one second instead of 300 ms for delayed formats. The 64 MiB aggregate limit and conditional clipboard restoration are unchanged. Desktop regression includes 900–1400 ms Shift holds, both key-release orders, pending-action cancellation and 450 ms delayed clipboard rendering. These fixes preserve the native implementation and existing optimization choices.

After the final 22-case Chromium run and 1.5 seconds idle, the current Klats process used **21.69 MiB working set** and **4.34 MiB private committed memory**, with update checks disabled. As above, this is a single local observation and excludes Chrome's process memory.

## Decision

Keep the C++/Win32 implementation. A complete Rust rewrite is not justified by RAM savings alone. Both implementations would use the same Windows keyboard hooks, clipboard, layouts, tray icon and native dialogs. The important improvements found here concern allocation behavior and dependency lifetime, rather than a managed-language runtime.

Rust remains a reasonable maintenance choice if memory safety becomes a separate project goal. No Rust port or Rust memory benchmark was produced, so an exact saving from a rewrite cannot be claimed.

## Measurements

Local x64 release builds, MSVC 19.44, Windows 11 26H1 build 28000.2956. Baseline: inherited Windows 0.1.1 at commit `76694a8df45e69c3830cb87344ae5d32c09b4c36`. Both builds use the static CRT. Update checks were disabled in the benchmark, and both used the same small clipboard sentinel.

The desktop fixture used RichEdit and real hotkeys for ten EN/RU selections, one selection containing an emoji, ten more EN/RU selections, then five seconds of idle time. Both comparison runs passed. Values are one local observation per stage, not a statistically established bound; Windows, other clipboard readers, UI use and clipboard size affect the result. These are process working set and private committed bytes, measured with `GetProcessMemoryInfo`, not Task Manager's sometimes different columns.

| Stage | 0.1.1 working set, MiB | 0.1.2s working set, MiB | 0.1.1 private, MiB | 0.1.2s private, MiB |
| --- | ---: | ---: | ---: | ---: |
| Fresh startup | 15.43 | 14.47 | 3.27 | 2.94 |
| After ten EN/RU conversions | 16.98 | 14.87 | 4.28 | 3.21 |
| After Unicode and ten more conversions | 17.07 | 16.07 | 4.14 | 3.77 |
| After five seconds idle | 17.03 | 16.03 | 4.06 | 3.69 |

After the EN/RU batch, private committed memory decreased by about 25% and working set by about 12%. The initial 0.1.2s release EXE was **392,704 bytes**, versus **407,552 bytes** for the baseline: about **3.6% smaller**, while adding last-word conversion and its settings. Changes to executable naming/instance detection after the memory comparison are included in that release size and its final functional regression.

The pre-existing user process had a much larger footprint after normal use. Its lifetime, clipboard contents and UI state were uncontrolled, so it is not used as the numerical baseline above.

## What changed

- ASCII and ordinary Russian characters take a small Unicode fast path. ICU remains available through delayed loading for other characters, combining marks, emoji, other alphabets and full Unicode behavior. In the benchmark ICU was absent after the EN/RU stage and present after the emoji stage.
- GDI+ draws the same tray glyph, then shuts down and unloads. Its worker and codecs are no longer kept alive for the lifetime of the tray process. No icon artwork was replaced.
- The update-checking DLL loads only when an update check is used. Network behavior still follows the saved setting.
- Release compilation uses whole-program optimization, size optimization, function/data elimination and no RTTI. The CRT stays static so no Visual C++ redistributable or extra DLL is required.
- Integer formatting uses `std::to_chars`. Removing general printf formatting from the production EXE avoids bringing its locale and floating-point formatting code into an integer-only log/version path.
- The operation pipeline releases unused process-heap caches after 500 ms without another conversion. This decommits unused heap memory where Windows can do so. It does not call `EmptyWorkingSet` or hide live memory by forcing page eviction.
- Clipboard snapshots now have an aggregate **64 MiB** budget, rather than allowing every format to consume up to 64 MiB independently. A larger snapshot cancels the operation before changing the clipboard. The budget is for the saved snapshot, not an upper bound on the whole process: original clipboard handles, replacement data and restoration copies can coexist temporarily.
- Settings-window icons are destroyed when their window closes.

An experiment with the Segment Heap manifest option increased temporary allocations on this workload, so it was excluded from the release. The final implementation uses the normal Windows heap and explicit reclamation of unused caches. Heap diagnostics showed stable live allocation totals while committed heap pages grew; this pointed to retained allocator memory rather than a proportional growth in live text buffers.

Microsoft documents [delayed DLL unloading](https://learn.microsoft.com/en-us/cpp/build/reference/linker-support-for-delay-loaded-dlls?view=msvc-170), [heap-cache optimization](https://learn.microsoft.com/en-us/windows/win32/api/heapapi/nf-heapapi-heapsetinformation), and the [Segment Heap manifest option](https://learn.microsoft.com/en-us/windows/win32/sbscs/application-manifests#heaptype). The choice above follows the local measurements rather than assuming a different allocator is always better.

## Rust: benefit, cost and conditions

A small Rust implementation using native Win32 calls could have a similar footprint. Its main potential benefit would be stronger ownership and lifetime checks around internal state. It would still need carefully reviewed unsafe FFI for hooks, callback lifetimes, clipboard handle ownership, input injection and Windows messages.

Changing language does not remove Windows DLLs, clipboard snapshots or allocator caches. A port that retains the same eager dependencies can retain the same memory costs. Adding a web UI or a large cross-platform GUI stack would also change the dependency budget substantially; that is unnecessary for this Windows-only utility.

If a rewrite is considered later:

1. Preserve the existing native dialogs and the single-EXE distribution. Start with a minimal Win32 tray/hook/clipboard prototype, without a new UI framework.
2. Compare the same native desktop scenarios, clipboard contents, enabled layouts and update settings. Measure startup, repeated operations, large clipboard peaks and idle memory; verify resource/handle counts too.
3. Evaluate release size with LTO, size optimization, stripped debug information and the chosen panic/CRT policy. Rust exposes these settings, but they do not prove a RAM improvement: see the official [rustc code-generation options](https://doc.rust-lang.org/rustc/codegen-options/index.html).
4. Require demonstrated improvement and feature parity before replacing working conversion and clipboard logic. Memory safety or maintainability can justify a port independently of RAM, but should be stated as separate objectives.

Recommendation: keep this C++ version, retain the desktop regression, and profile a concrete workload again if memory remains a problem. There is no evidence here for promising a multiple-fold memory reduction from Rust alone.

## Verification and limits

The release was built locally with core tests and desktop Edit/RichEdit regression. Desktop coverage includes mixed EN/RU selection in both active layouts, default hotkeys, last-word conversion with zero/one/many trailing spaces or a tab, empty/whitespace-only fields, preceding lines, emoji, repeated operations, settings reassignment/reset/conflict handling, clipboard restoration and the aggregate snapshot limit. The versioned portable filename also reuses an existing instance.

The test runner saves/restores application settings, autostart and the previous running EXE. Its fixture preserves the clipboard. Run it with the keyboard and mouse idle:

```powershell
.\windows\tests\e2e\run.ps1
.\windows\tests\e2e\run.ps1 -Browser
.\windows\tests\e2e\run.ps1 -Benchmark -BaselineExe C:\path\to\original\Klats.exe
```

Windows 10 1903 is still the declared minimum. Runtime checks were performed on the Windows 11 host above; compatibility with every editor, terminal or remote application is not claimed. In the updated 0.1.2s build, last-word conversion uses editor or accessibility APIs and safely declines if the exact word range cannot be verified; it no longer uses Home/Shift+arrow navigation.
