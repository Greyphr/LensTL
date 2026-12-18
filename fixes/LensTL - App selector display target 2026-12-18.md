# LensTL - App selector / display target (2026-12-18)

## What was added
Launcher now has a **"Show translations over"** dropdown listing:
- `Full screen (whole monitor)` (default = old behaviour)
- every visible top-level application window (title - exe name), with a **Refresh** button

Choosing an application makes LensTL follow that window:
- The overlay window is moved/resized to the app's **client area** and tracks moves/resizes (polled every scan tick).
- Translations are only captured/shown while that app is the foreground window (owned dialogs count too).
- When another app is in front, or the target is minimized/hidden/closed, the overlay content is cleared.
- Screen capture is re-initialised for the new area whenever the window moves/resizes.
- Launcher passes the selected window to LensTL as `--target-hwnd=<hwnd>`; full screen launches with no argument.
- Combo/Refresh are disabled while LensTL is running.

## Files touched
- `launcher/launcher.cpp`: combo + Refresh button, window enumeration (filters tool/cloaked/shell/minimized/own windows, sorts by exe+title, keeps selection on refresh), passes `--target-hwnd=<hwnd>`, validates stale target, layout/window height adjusted.
- `src/main.cpp`: parses `--target-hwnd=<decimal>` with CommandLineToArgvW; fails with a clear message if the window is gone; passes HWND to Pipeline.
- `src/pipeline.h` / `src/pipeline.cpp`: optional target HWND; follows client rect via GetClientRect/ClientToScreen; foreground check (GetForegroundWindow + GA_ROOT / GA_ROOTOWNER); `SetBounds` on move; re-init capture on resize/move; hide/clear when inactive; region_* offsets still supported relative to the target.
- `src/overlay.h` / `src/overlay.cpp`: new thread-safe `Overlay::SetBounds(RECT)` (posts WM_APP+2, SetWindowPos HWND_TOPMOST).
- `CMakeLists.txt`: LensTL links shell32; LensTL_Launcher links dwmapi.
- `README.md`: launcher target selection documented.

## Verification (Release build)
- Launcher screenshot shows new dropdown + Refresh; list enumerated open windows (Discord, Eden, terminals, test app...).
- Target mode test with a WinForms window titled "LensTL Test App":
  - LensTL cmd line: `LensTL.exe --target-hwnd=2230886`
  - Overlay rect exactly matched the test app client area (640x360).
  - Moving the window: overlay followed within ~250 ms.
- Full screen mode test: LensTL launched with no args, overlay rect = full monitor 1920x1080.
- Stop: LensTL + helper (both python processes) gone, port 8765 closed. Exit: launcher exits.

## Notes
- Target HWND is captured at Start; if the app is closed and reopened, click Refresh and Start again.
- `run_lensTL.bat` still starts in full screen mode.
