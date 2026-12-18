# LensTL - Installer 1.1.2 release (2026-12-18)

## What was done
- Updated README version references to 1.1.2.
- Rebuilt NSIS installer from current build\Release:
  `dist\LensTL_Setup_1.1.2.exe` (~67 MB).
  Includes new legacy Windows 10 fallback (older builds without WDA_EXCLUDEFROMCAPTURE hide the overlay during each
  screen grab), plus 1.1.1 responsiveness improvements (adaptive scan pacing, 80 ms scan, greedy helper decoding,
  8 threads) and 1.1.0 features (clipping fix, Main/Hotkeys tabs, Start/Stop hotkeys, opacity/font controls,
  Setup/Repair dependency installer, bundled model).
- Removed old local 1.1.1 installer from dist/.
- Committed & pushed README/fix note to main.
- Published GitHub release `v1.1.2` ("LensTL 1.1.2") with asset `LensTL_Setup_1.1.2.exe` (not committed to repo).
