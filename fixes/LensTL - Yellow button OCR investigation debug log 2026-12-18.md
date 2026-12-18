# LensTL - Yellow button not translated investigation + debug log (2026-12-18)

## Report
User: on the WeGameMiniLoader launcher screen, the yellow button text `开始下载` was not translated
(worked before). Screenshot: `C:\Users\User\Pictures\Screenshots\Screenshot 2026-12-18 020614.png`.

## Investigation
- Captured the real WeGameMiniLoader window content (class MainWindow, 810x510) via DWM thumbnail and OCR'd it
  with Windows OCR (zh-Hans-CN), plus the user's own screenshot:
  - line `开始下载` found at x=373 y=401 (64x16), words 开/始/下/载 adjacent (no split).
  - bottom agreement line and `自定义安装` also found.
- Helper translation test: `开始下载` => "Start Downloading" (non-empty).
- Ran a simulation: WinForms window 810x510 showing the real WeGame screenshot as background, with the same
  launcher settings the user had (auto_font=0, font_px=10, bg_opacity=75), targeting that window:
  - Debug log: OCR raw includes `开始下载 (373,401 64x16)`, block translated to "Start Downloading",
    UpdateLayeredWindow OK with blocks.
  - Also verified full-screen mode: OCR raw includes `开始下载 (481,532 64x16)` => translated.
  - Verified overlay rendering visually (temporary test hook disabling WDA exclusion): translucent box +
    white "Start Downloading" text drawn over the yellow button; with WDA on, screen capture does not see overlay.
- Conclusion: current build recognises, translates and renders the yellow button correctly in tests.
  Could not reproduce the miss directly; likely causes on user side: stale launcher/exe or window state at the time.
  Added always-on diagnostic log to diagnose any remaining case.

## Changes
- `src/pipeline.cpp`: `LensTL_debug.log` is now written next to LensTL.exe on every run (truncated at Run start,
  capped at 4 MB; disable with `LENSTL_DEBUG_LOG=0`). Logs Run start (target/area/settings), target active,
  OCR raw lines with rects, grouped blocks, translations and translator errors.
- `README.md`: troubleshooting section about the debug log.
- (Temporary test hook `LENSTL_TEST_NO_EXCLUDE` used for visual verification was removed before commit.)

## How to use for diagnosis
1. Fully exit any running LensTL Launcher from the system tray (right-click > Exit), then start the freshly built
   `LensTL_Launcher.exe`.
2. Reproduce the missing translation, then open `LensTL_debug.log` next to `LensTL.exe`.
   - If `开始下载` is missing from `OCR raw` => OCR didn't see it.
   - If present in `Blocks` but no matching `Translated` line / error => translation problem.
   - If translated => overlay/drawing issue.

## Verified
- Release rebuild (without test hook) + WeGame simulation run: log shows OCR raw + Blocks + Translated "Start Downloading".
