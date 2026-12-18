# LensTL - README refresh + installer 1.1.0 pushed to repo (2026-12-18)

## What was done
- Rewrote README.md to match the current app:
  - Removed outdated "written without being compiled" status and "solid black box" wording.
  - Split Requirements into "To run (installer)" and "To build from source".
  - Documented the single NSIS installer (`dist\LensTL_Setup_1.1.0.exe`), per-user install, bundled model,
    Setup / Repair, what it installs (Chinese OCR via Add-WindowsCapability, VC++ runtime, Python + helper venv +
    packages, model if missing), `-CheckOnly`, install_log.txt, OCR install troubleshooting, portable/Setup.bat fallback.
  - Documented launcher Main tab (app selector/full screen, auto-fit + manual font size, box widening/wrapping so
    English text is never clipped, background opacity), tray behaviour, Setup / Repair.
  - Documented Hotkeys tab, defaults table (Start CTRL+ALT+S, Stop CTRL+ALT+X, Toggle CTRL+ALT+T, Rescan CTRL+ALT+R,
    Quit CTRL+ALT+Q), launcher.ini persistence and command-line overrides.
  - Updated How it works, file table (launcher tabs/hotkeys, installer NSIS files, fixes/), design points (per-pixel
    alpha, box measuring/widening, target-window following), known limitations and debug log.
- `.gitignore`: removed `/dist/` ignore so the installer exe can be stored in the repo; deleted old dist artifacts
  (LensTL_Setup_1.0.0.exe, stale LensTL_portable.zip).
- Rebuilt NSIS installer with version 1.1.0: `dist\LensTL_Setup_1.1.0.exe` (includes updated README, current exes
  with clipping fix + hotkeys tab, helper scripts, model + tokenizer).
- Committed and pushed README, .gitignore, and the installer exe to origin/main.
