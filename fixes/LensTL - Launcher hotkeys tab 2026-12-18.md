# LensTL - Launcher hotkeys tab + Start/Stop global hotkeys (2026-12-18)

## What was added
Launcher window now has tabs: **Main** and **Hotkeys** (SysTabControl32; window client 440x400).

### Hotkeys tab
- Five capture boxes (click a box, press the key combo; Esc/Backspace/Delete clears; no typing):
  - Start LensTL (default CTRL+ALT+S)
  - Stop LensTL (default CTRL+ALT+X)
  - Toggle overlay on/off (default CTRL+ALT+T)
  - Force rescan (default CTRL+ALT+R)
  - Quit LensTL (default CTRL+ALT+Q)
- Edit subclass (HotkeyEditProc) converts key presses + Ctrl/Alt/Shift/Win modifiers to "CTRL+ALT+S"-style text
  (A-Z, 0-9, F1-F24; other keys ignored).
- While a box is focused the launcher temporarily unregisters its Start/Stop hotkeys so the combo can be captured;
  on focus loss it validates (format + duplicates), saves to launcher.ini `[hotkeys]`, re-registers Start/Stop and
  shows a note. Invalid/duplicate entries keep previous hotkeys active and show a message.
- Hiding the window while editing moves focus first so changes are applied and hotkeys re-registered.

### Global Start/Stop
- Launcher registers Start/Stop hotkeys via RegisterHotKey on its window; WM_HOTKEY -> DoStart()/DoStop().
  Works while launcher is hidden in the tray: Start hotkey launches helper + LensTL (if stopped & deps OK);
  Stop hotkey stops both (if running/starting).
- Launcher passes overlay hotkeys to LensTL via new args `--hk-toggle=`, `--hk-refresh=`, `--hk-quit=`.
- `src/config.h/.cpp`: ParseHotkeyString() exposed (moved out of anonymous namespace).
- `src/main.cpp`: LaunchArgs parses --hk-toggle/--hk-refresh/--hk-quit and overrides cfg hotkeys.
- `src/overlay.cpp` (from previous fix, same working tree) unchanged here.

## Verified
- Build Release OK.
- Launcher screenshots: Main tab layout good; Hotkeys tab shows 5 fields with defaults and note.
- Global hotkeys via simulated key presses: CTRL+ALT+S started helper (port 8765) + LensTL with args
  `--hk-toggle=CTRL+ALT+T --hk-refresh=CTRL+ALT+R --hk-quit=CTRL+ALT+Q`; CTRL+ALT+X stopped LensTL+helper (port
  closed), launcher stayed alive.
- Capture test: clicked a hotkey box, pressed CTRL+SHIFT+F8 -> field updated and launcher.ini saved
  `toggle=CTRL+SHIFT+F8` (reset launcher.ini to defaults afterwards).
- Final rebuild sanity: hotkey start/stop again OK; test processes and logs cleaned up.

## Notes
- Start/Stop require launcher running (tray or window). Toggle/Refresh/Quit require LensTL running.
- Existing config.ini [hotkeys] still works when running LensTL.exe directly without the launcher.
