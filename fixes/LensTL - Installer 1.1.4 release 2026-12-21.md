# LensTL - Installer 1.1.4 release (2026-12-21)

## What was done
- Updated README version references to 1.1.4.
- Rebuilt NSIS installer from current build\Release with `make_installer.ps1 -Version 1.1.4`:
  bundles exes (dark launcher, multi-language OCR filter, translation memory, auto subtitles), helper scripts
  (server.py, subtitles.py, setup_model.py), model/tokenizer (zh), model-ja/de/ru + tokenizers, whisper-base model,
  installer scripts, config.example.ini, README.
- Removed old local 1.1.3 installer from dist/.
- Committed & pushed README/fix note; published GitHub release v1.1.4 with asset LensTL_Setup_1.1.4.exe
  (installer not committed to repo; dist/ gitignored).
