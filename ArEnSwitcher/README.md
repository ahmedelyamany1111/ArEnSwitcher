# ArEn Switcher

A tiny, native Windows background utility that fixes text typed in the wrong
keyboard layout. Select text, press **Ctrl+Q**, and the selection is converted
between **US English** and **Arabic (101)**.

* Single statically-linked `.exe`, no console window, no installer, no runtime.
* Lives in the system tray; idle footprint is about **11 MB working set**
  (1.8 MB private) and the executable is ~270 KB.
* Works in any application that supports Ctrl+C / Ctrl+V on a text selection.

## Build

Requirements: Windows 10/11 x64 and MinGW-w64 `g++` + `windres`
(on this machine installed through WinLibs:
`winget install BrechtSanders.WinLibs.POSIX.UCRT`).

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

The script generates the tray icons, compiles the application with static
libgcc/libstdc++, builds the unit tests and the integration harness, and runs
the mapping tests. Output:

```
dist\ArEnSwitcher.exe
```

The only imported DLLs are OS components (`KERNEL32`, `USER32`, `SHELL32`,
`ADVAPI32` and the UCRT `api-ms-win-crt-*` forwarders that ship with Windows).
The PE subsystem is `Windows GUI`, so no console window is ever created.

## Usage

1. Start `dist\ArEnSwitcher.exe`. A tray icon appears (teal = active).
2. Select text (mouse or Shift+Arrows) and press **Ctrl+Q**.
3. The text is replaced in place and the input language switches to the
   converted language, so you can keep typing in the right layout.

Double-clicking the tray icon also converts the current selection.

### Tray menu

| Item | Behaviour |
| --- | --- |
| Convert selection now | Same as Ctrl+Q (disabled while paused) |
| Pause / Resume | Unregisters / re-registers the global hotkey and updates the tooltip and icon |
| Switch input language after conversion | Toggles `WM_INPUTLANGCHANGEREQUEST` for the target window (persisted in the registry, on by default) |
| Run on Windows Startup | Adds/removes `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\ArEnSwitcher` |
| Exit | Unregisters the hotkey, removes the tray icon and exits |

A second launch is refused by a named mutex, so duplicate tray icons cannot
appear.

## Conversion logic

`src/mapping.cpp` contains the full Windows **Arabic (101)** table, taken from
the layout overview at kbdlayout.info (`KBDA1.DLL`, Windows 11).

Direction is chosen by the majority of characters: more Arabic than Latin
letters converts Arabic → English, otherwise English → Arabic. Digits and
punctuation are passed through unchanged where no layout key applies.

Examples:

| Input | Output |
| --- | --- |
| `hello` | `اثممخ` |
| `Hello` | `أثممخ` |
| `b` / `B` | `لا` / `لآ` |
| `G` / `T` | `لأ` / `لإ` |
| `H` / `Y` / `N` | `أ` / `إ` / `آ` |
| `;` `'` `,` `.` `/` `[` `]` backtick | `ك` `ط` `و` `ز` `ظ` `ج` `د` `ذ` |

Arabic → English checks the two-character ligatures **لا لأ لإ لآ before the
single ل**, so `لا` becomes `b` rather than `g` + `a`. Arabic punctuation maps
to its ASCII equivalent (`،` → `,`, `؛` → `;`, `؟` → `?`).

### Known ambiguities (inherent to the layout)

* `g` followed by `h` produces the same two code points as the single ligature
  key `b`; reverse conversion deliberately prefers the ligature.
* Uppercase `C D F L V Z` type ASCII punctuation (`} ] [ / { ~`) on the Arabic
  layout. The reverse pass keeps ASCII characters verbatim, so URLs and code in
  Arabic text are not corrupted; those six uppercase letters are one-way.
* The Arabic comma/semicolon keys (`K`, `P`) are recovered as `,` and `;`,
  matching what a user typing in English expects.

## Clipboard handling

On Ctrl+Q the app:

1. snapshots the clipboard (all byte-copyable formats, capped at 32 MB),
2. waits for the physical modifiers to be released (up to 900 ms),
3. sends Ctrl+C and polls until the target commits the selection,
4. converts the text and puts the result on the clipboard,
5. sends Ctrl+V, waits 350 ms, then restores the original clipboard.

If the selection is empty, unchanged after conversion, or the foreground window
changes mid-flight, the clipboard is restored and nothing is pasted. Consoles
(`conhost`, Windows Terminal, mintty, PuTTY) are skipped because a synthetic
Ctrl+C would interrupt a running process there. Elevated windows cannot be
driven from a non-elevated process (Windows UIPI); Ctrl+Q simply does nothing
there.

## Tests

```powershell
# mapping unit tests (142 checks) + build
powershell -ExecutionPolicy Bypass -File build.ps1

# end-to-end tests (real Ctrl+Q, clipboard restore, pause, startup, mutex)
powershell -ExecutionPolicy Bypass -File tools\integration_test.ps1

# idle memory footprint
powershell -ExecutionPolicy Bypass -File tools\measure.ps1
```

The integration test uses `build\test_harness.exe`, a throwaway window with a
real edit control, so it exercises the actual SendInput / clipboard pipeline.
It briefly takes focus, converts text both ways, and verifies the clipboard is
restored.

## Layout

```
src\mapping.h, mapping.cpp   pure conversion tables + direction detection
src\main.cpp                 hotkey, clipboard, tray, startup, single instance
assets\app.rc, *.ico         embedded icons and version info
tests\test_mapping.cpp       unit tests (console)
tests\test_harness.cpp       focusable edit window for integration tests
tools\make_icons.ps1         regenerates the tray icons
tools\integration_test.ps1   end-to-end verification
tools\measure.ps1            launches, measures, closes cleanly
build.ps1                    release build
```

Settings live in `HKCU\Software\ArEnSwitcher` (only `SwitchLayout`). Deleting
that key and removing the startup entry fully uninstalls the app.
