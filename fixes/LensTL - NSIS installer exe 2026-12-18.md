# LensTL - NSIS installer exe (2026-12-18)

## What was added
A real single-file installer like an Electron app's setup exe (NSIS, not Electron itself since LensTL is C++/Python):
- `dist\LensTL_Setup_1.0.0.exe` (~67 MB) - the installer to send to friends.
- `installer/lensTL_installer.nsi` - NSIS script:
  - per-user install (`RequestExecutionLevel user`, no admin needed) to `%LOCALAPPDATA%\Programs\LensTL`
    (overridable on the Directory page),
  - welcome page explains the in-app Setup step,
  - bundles LensTL.exe, LensTL_Launcher.exe, install_lensTl.ps1, Setup.bat, run_lensTL.bat, config.example.ini +
    default config.ini, README.md, helper scripts and the prebuilt model + tokenizer (NO .venv),
  - creates Desktop + Start Menu shortcuts (LensTL + Uninstall LensTL),
  - registers in HKCU Uninstall key (DisplayName, Version, Publisher, Icon, EstimatedSize, UninstallString) ->
    appears in Settings > Apps,
  - finish page has "Run LensTL Launcher" checkbox (checked).
  - uninstaller removes shortcuts, install dir (incl. helper venv/model), registry keys.
- `installer/make_installer.ps1` - stages files from `build\Release`, finds/installs NSIS (winget NSIS.NSIS if
  missing), runs makensis with relative /D paths (NSIS resolves paths relative to the .nsi dir), writes
  `dist\LensTL_Setup_<version>.exe`.

## Flow for the friend
1. Run `LensTL_Setup_1.0.0.exe` (no admin) -> installs, launches LensTL Launcher.
2. Launcher shows missing items + Setup / Repair enabled.
3. Click Setup / Repair -> UAC -> installs Chinese OCR (Windows Update), VC++ runtime if missing, Python 3 + helper
   venv + pip packages (model already bundled) -> status "Setup complete".
4. Pick game/full screen -> Start. Uninstall via Settings > Apps.

## Verified
- NSIS 3.13 installed via winget; `make_installer.ps1 -Version 1.0.0` built
  `C:\DEV BUILD\LensTL\dist\LensTL_Setup_1.0.0.exe` (67 MB).
- Silent install test to a temp dir (`/S /D=...`): exit 0, all files + helper model/tokenizer/config.ini present,
  Desktop + Start Menu shortcuts and HKCU uninstall entry created with correct metadata.
- Silent uninstall (`uninstall.exe /S`): exit 0, install dir, shortcuts and registry keys all removed.

## Notes
- Not literally Electron; NSIS gives the same install/launch/uninstall experience with a tiny installer.
- Installer is unsigned -> SmartScreen warning possible ("More info -> Run anyway").
- Target PC needs admin approval + internet once when clicking Setup / Repair.
- Model/tokenizer are bundled (no HF download on target); Python packages (~1 GB) are still downloaded by Setup.
