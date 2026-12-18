# LensTL - Responsiveness / latency improvements (2026-12-18)

## Goal
Reduce ~1 s delay before translations appear after text changes.

## Changes
1. `src/pipeline.cpp` - adaptive scan pacing:
   - Before: `WaitFor(scanIntervalMs)` at the top of every loop; after OCR+translation (e.g. 500 ms) it still waited
     the full scan interval (300 ms) before the next capture -> wasted fixed delay on every change.
   - Now: loop tracks `nextScan = now + scanIntervalMs`; at the top it waits only for the remaining time. Cycle time
     = max(scanInterval, workTime); slow frames are followed immediately by the next capture.
   - Debug log now records OCR ms and translation ms: `OCR raw (N, X ms)` / `Translated (X ms)`.
2. Faster scan interval:
   - `src/config.h` default `scanIntervalMs` 300 -> 80; `config.example.ini` `scan_interval_ms = 80` (clamped 50-2000).
   - Launcher passes `--scan-ms=80` to LensTL (new arg parsed in `src/main.cpp`), so existing installs with
     `scan_interval_ms = 300` in their config.ini also get the responsive default when launched from the launcher.
3. `helper/server.py`:
   - `BEAM_SIZE` from env `LENSTL_BEAM_SIZE`, default 1 (greedy) instead of beam 2 - ~15-20% faster translation.
   - `THREADS` default `min(8, cpu_count)` instead of 4 (env `LENSTL_THREADS` still overrides).
4. README updated (launcher args, scan interval, helper tuning, latency note).

## Measured on this PC
- Helper (build\Release venv), after warm-up:
  - beam 2 / 4 threads: 36 ms (开始下载), 85 ms (确定要退出游戏吗?), 306 ms (long agreement line), 124 ms (5 texts)
  - beam 1 / 8 threads: 25 ms, 74 ms, 257 ms, 105 ms
- LensTL target mode on an 860x340 test window: OCR ~30-64 ms, translate ~161-173 ms for 7 blocks.
- Full-screen 1920x1080 with lots of text: OCR ~532 ms (dense desktop text) - target-window mode is much faster.
- Launcher hotkey start passed `--scan-ms=80`; helper/LensTL started & stopped cleanly.

## Result
End-to-end latency after a change is now roughly poll wait (<=80 ms) + OCR + translation (+ paint), typically
~0.3-0.5 s for a game/app window instead of ~1 s.

## Notes
- If quality is preferred over speed, set env `LENSTL_BEAM_SIZE=2` (helper server) - slightly slower.
- Installer/release not rebuilt in this commit (build\Release exes + helper scripts are updated).
