# LensTL - Installer 1.1.1 release (2026-12-18)

## What was done
- Updated README version references to 1.1.1.
- Rebuilt NSIS installer from current build\Release (includes responsiveness improvements: adaptive scan pacing,
  80 ms scan interval / --scan-ms=80, helper greedy decoding beam_size=1 default, up to 8 CPU threads, plus earlier
  1.1.0 features: clipping fix, launcher Main/Hotkeys tabs, Start/Stop global hotkeys, opacity/font controls,
  Setup/Repair dependency installer, bundled model + tokenizer, updated README).
- Output: `dist\LensTL_Setup_1.1.1.exe` (~67 MB); old local 1.1.0 installer removed.
- Committed & pushed README/fix note to main.
- Published GitHub release `v1.1.1` ("LensTL 1.1.1") with asset `LensTL_Setup_1.1.1.exe` (installer is NOT
  committed to the repo; dist/ stays gitignored).
