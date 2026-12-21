# LensTL - Chinese-only OCR filter + persistent translation memory review/build (2026-12-21)

## Patches reviewed
1. `src/chinese_filter.h` + `src/ocr.cpp`
   - OcrReader now collects OCR words per segment and runs `ChineseParts()`:
     - drops English-only words/lines and icon/line lookalike CJK chars (一丨丿丶亅乚口)
     - keeps Chinese + trailing numbers/punctuation; allows embedded English runs up to 12 letters
       (e.g. 打开 Steam 客户端); longer English runs split the block (打开 / 菜单).
   - Review: logic correct for leading/embedded/trailing English cases; no compile issues.
   - Observed during test: an English-only label can still leak if Windows OCR misreads it as a single
     non-lookalike CJK char (e.g. "Start Game" -> OCR "戊" -> kept & translated "E."). OCR accuracy issue, not
     a filter bug; single-char Chinese labels (是/否) are legitimate so not dropped.
2. `src/memory_store.h` + `src/translator.cpp/.h`
   - Translations persisted to `LensTL_memory_offline.tsv` or `LensTL_memory_deepl_<target>.tsv` next to exe,
     UTF-8 `source<TAB>translation` lines, loaded into cache on startup; incomplete last line skipped.
   - Max cache 5000 -> 50000; cache overflow clears cache + removes memory file.
   - Review: UTF-8 round-trip verified (winrt::to_string / to_hstring), partial last line skipped, empty
     translations not cached/saved. Minor fix applied: avoid writing duplicate memory lines when the same source
     appears twice in one batch (`isNew` guard).

## Other changes
- `.gitignore`: ignore `LensTL_memory_*.tsv`.
- README: documented Chinese-only OCR filtering and persistent translation memory.
- Rebuilt Release (`LensTL.exe`, `LensTL_Launcher.exe`) successfully.

## Verified
- Mixed test window (开始游戏 / Start Game / 打开 Steam 客户端 / 打开 Superlongenglishword 菜单 / HP 100 生命值 /
  一一一 / Press Space to continue / 金币 100 / 设置):
  - Chinese-only and mixed lines translated; long embedded English split into separate Chinese blocks (打开, 采单);
    English-only "Press Space to continue" and lookalike "一一一" dropped; HP 100 dropped with leading English.
  - Memory file created with correct UTF-8 Chinese sources and English translations.
  - Second run with helper stopped: all blocks translated in 0 ms from memory, 0 translation failures.
- Test processes and test memory/debug files cleaned up.
