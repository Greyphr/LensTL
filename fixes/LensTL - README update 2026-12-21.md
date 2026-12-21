# LensTL - README update (2026-12-21)

- Added Features section (offline/DeepL, overlay modes, launcher, hotkeys, readable output, Chinese-only OCR filter,
  translation memory, low latency, easy install/legacy Windows support).
- Installer section now points to the GitHub Releases page (latest 1.1.3) and notes dist installer is not committed.
- Clarified launcher.ini/config.ini settings wording; documented helper env overrides (LENSTL_BEAM_SIZE,
  LENSTL_THREADS, LENSTL_PORT, LENSTL_DEVICE).
- Updated How it works diagram (ChineseParts filter, memory store) and file table (chinese_filter.h, memory_store.h).
- Added known-limitation notes: OCR misread of English labels as single CJK char can slip through the filter;
  translation memory 50k cap/reset and how to clear it.
