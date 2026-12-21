# LensTL - Installer 1.1.3 release (2026-12-21)

## What was done
- Updated README version references to 1.1.3.
- Rebuilt NSIS installer from current build\Release: `dist\LensTL_Setup_1.1.3.exe` (~67 MB).
  Includes Chinese-only OCR filter (English lines/lookalikes not translated or covered), persistent translation
  memory (`LensTL_memory_*.tsv`, instant cached translations across runs), plus all 1.1.2 legacy Windows fallback,
  1.1.1 responsiveness work and 1.1.0 features.
- Removed old local 1.1.2 installer.
- Committed & pushed README/fix note; published GitHub release v1.1.3 with asset `LensTL_Setup_1.1.3.exe`
  (installer not committed to repo).
