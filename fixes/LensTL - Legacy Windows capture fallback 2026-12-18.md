# LensTL - Legacy Windows compatibility (pre-2004) capture fallback (2026-12-18)

## Issue
Friend on an older Windows 10 build: "This version of Windows cannot hide the overlay from screen capture (needs
Windows 10 version 2004 / build 19041 or newer)... Exiting." `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`
is only available on Windows 10 2004 (build 19041)+.

## Fix: hide-on-capture fallback
- `src/overlay.cpp/.h`:
  - If `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)` fails (old Windows), or env `LENSTL_LEGACY_CAPTURE=1`
    forces it, Overlay sets `legacyHide_ = true` and `excluded_ = true` (app keeps running).
  - New `Overlay::LegacyHideCapture()` and `SetCaptureVisibility(bool)` (synchronous SendMessage WM_APP+3 to the
    overlay window; WndProc does `SetWindowPos(... SWP_HIDEWINDOW/SWP_SHOWWINDOW | NOMOVE|NOSIZE|NOZORDER|NOACTIVATE)`).
- `src/pipeline.cpp`:
  - When `legacyHide_`: before each `capture.Grab`, hide overlay -> `DwmFlush()` (wait for hidden frame to compose)
    -> BitBlt -> show overlay immediately. OCR still reads original pixels (no self-feedback).
  - Legacy mode uses a slower poll `max(scanIntervalMs, 250)` ms so the brief hide doesn't blink too often.
  - Debug log Run start now includes `legacyCapture=0|1 scanMs=...`; OCR/translation timings kept.
  - Added `#include <dwmapi.h>`; CMakeLists links `dwmapi` for LensTL.
- `src/main.cpp`: failure message wording updated (no longer cites 2004 requirement since fallback exists).
- README: requirements + design points + known limitations updated (older Win10 compatibility mode, slight blink,
  250 ms scan, LENSTL_LEGACY_CAPTURE=1 test flag; Win 8.1/7 still unsupported because Windows OCR is Win10+).

## Verified (on Win11 with LENSTL_LEGACY_CAPTURE=1 forcing the fallback)
- Test window with small Chinese labels, LensTL target mode:
  - Debug log: `Run start ... legacyCapture=1 scanMs=250`, OCR raw = Chinese lines only (~20-67 ms),
    translation succeeded (`Translated (115 ms)` incl. "Are you sure you want to quit the game?"), 0 self-feedback
    English OCR lines -> hide/DwmFlush/grab/show cycle works and excludes the overlay.
  - Process responsive/alive; screenshot polling showed overlay visible in 10/12 frames (brief hide only during grab),
    boxes rendered normally (clipping fix intact).
- Normal mode (Win11 native WDA) unchanged; launcher/installer untouched.

## Note
- Installer/release not rebuilt yet (user can ask for 1.1.2).
- This fixes older Windows 10 builds (e.g. 1909/LTSC 2019). Windows 7/8.1 cannot run Windows OCR.
