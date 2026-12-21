# LensTL - Installer 1.1.5 release (2026-12-21)

## What was done
- Launcher tab white-line/overlap fix (commit 4cd28ee): WS_CLIPSIBLINGS/WS_CLIPCHILDREN + non-overlapping layout.
- Included pending comment/docstring cleanup in helper/server.py, setup_model.py, subtitles.py,
  installer/install_lensTl.ps1, src/config.h, language_filter.h, main.cpp, overlay.cpp, pipeline.cpp, translator.cpp
  (comment-only edits; rebuilt Release exes).
- README version refs -> 1.1.5.
- Rebuilt NSIS installer `dist\LensTL_Setup_1.1.5.exe` (bundled zh/ja/de/ru models, Whisper base model, updated
  exes/helper scripts/README); removed local 1.1.4 installer.
- Committed & pushed; published GitHub release v1.1.5 with asset LensTL_Setup_1.1.5.exe (installer not in repo).
