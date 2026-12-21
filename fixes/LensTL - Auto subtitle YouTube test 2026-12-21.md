# LensTL - Auto subtitles real test on second monitor (YouTube) + fixes (2026-12-21)

## Test setup
- Second monitor: DISPLAY2 1920x1080 (1920,0..3840,1080), Chrome full-screen YouTube "(2602) Swallowed Star EP 224
  [MULTI SUB]" playing.
- Helper loopback audio captured from default speaker Headphones (Realtek) - RMS ~0.053 (audio present).
- LensTL run full-screen on monitor 2 (`config.ini monitor = 1` temporarily, restored to 0 afterwards) with
  `--subtitles=1 --source=zh --scan-ms=80`. Overlay rect confirmed 1920,0..3840,1080.

## Findings
1. First pass (opening credits music) produced no Whisper text (music, no speech) - expected.
2. Forced zh pass produced "I don't think so" after ~22s (cold Whisper model load + 3.5s chunks).
3. Full LensTL test with OCR enabled: YouTube video had Chinese on-screen subtitles/text -> OCR translated them
   continuously (52 translated blocks in 40s), so audio subtitles were correctly suppressed by the OCR-priority rule.
4. To test the "no subtitle" path, `min_cjk_chars = 99` was used so OCR produced 0 blocks. Initially LensTL showed
   no audio subtitles even though helper had seq updates: **WinRT HttpClient was caching the GET /subtitles/latest
   response** (LensTL kept seeing seq=0). Fixed by adding cache-busting `?t=<GetTickCount64()>` to the GET URL.
   Also added debug logs: `Subtitle state seq=... age=... ocrActive=... targetOk=...` and `Subtitle fetch failed: ...`.
5. After fix: helper produced seq=1 text "The first one is the first one." age=40ms; LensTL logged
   `Subtitle: The first one is the first one.` and displayed it.
6. Visual confirmation (legacy capture mode test): screenshot of monitor 2 shows the dark subtitle bar at
   bottom-center under the show: "The strong enemy is in the right place, the strong enemy is in the right place".
7. Whisper repeated the same clause twice in one chunk; added simple `dedupe()` in helper/subtitles.py to collapse
   identical comma-separated halves.

## Result
- Auto subtitles appear at the bottom-center of the selected monitor/app under the video.
- OCR translations take priority when on-screen text exists; audio subtitles appear when there are no on-screen
  text changes for 2.5s (age < 6s).
- ~3.5s chunking + Whisper base CPU: subtitles arrive a few seconds after speech; accuracy is basic (base model).
- Test processes stopped; config.ini monitor restored to 0; debug log removed.
