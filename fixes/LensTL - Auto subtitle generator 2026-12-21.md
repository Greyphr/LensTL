# LensTL - Auto subtitle generator (audio -> English) (2026-12-21)

## Feature
When enabled (launcher Main tab checkbox "Auto subtitles from audio (speech to English)", or `[subtitles] enabled = 1`
/ `--subtitles=1`), LensTL generates English subtitles from whatever audio the PC is playing - works for media
players, browsers/web pages, etc. Select the player/browser in "Show translations over" to keep subtitles over that
window, or Full screen.

## Implementation
- `helper/subtitles.py` (new): SubtitleService background thread.
  - Captures default speaker via WASAPI loopback (`soundcard`), 16 kHz mono, accumulates ~3.5 s chunks
    (LENSTL_SUB_CHUNK_SEC), skips silence.
  - `faster-whisper` WhisperModel (local `helper/whisper-base` if present, else LENSTL_WHISPER_MODEL default
    "base", CPU int8), `task="translate"` (speech -> English directly), language from selected game language.
  - Stores latest text + seq + age_ms; error string on failure.
- `helper/server.py`: `POST /subtitles/start {"lang":...}`, `POST /subtitles/stop`, `GET /subtitles/latest`.
- `helper/requirements.txt`: added `faster-whisper`, `soundcard`.
- `helper/setup_model.py`: downloads `Systran/faster-whisper-base` snapshot into `helper/whisper-base` if missing.
- `installer/install_lensTl.ps1`: checks/installs subtitle packages (pip requirements if missing) and Whisper model;
  `make_installer.ps1` bundles `whisper-base`; `.gitignore` ignores `helper/whisper-*/`.
- `src/translator.*`: subtitle client methods (start/stop/fetch latest) against local helper base URL; constructor
  takes localEndpoint.
- `src/config.*` / `src/main.cpp`: `[subtitles] enabled`, `--subtitles=0|1`.
- `src/overlay.*`: `SetSubtitle()` draws bottom-center subtitle box (white text, wrapped, translucent background,
  same alpha pipeline, bottom margin 36 px).
- `src/pipeline.cpp`: starts helper subtitles when enabled (retries every 2 s until helper ready), polls latest
  every 250 ms, shows subtitle when age < 6 s and no OCR translation change in last 2.5 s, hides when OCR active /
  target inactive / overlay disabled; stops subtitles on exit; logs `Subtitle: ...` in debug log.
- `launcher/launcher.cpp`: dark owner-draw checkbox "Auto subtitles from audio (speech to English)" under buttons
  (window client height 424, hint moved down); saved to launcher.ini `[subtitles] enabled`; passes `--subtitles=`;
  dependency check adds "subtitle packages" when enabled and faster_whisper/soundcard are missing.
- README updated (feature, launcher checkbox, helper files, limitations).

## Verified
- `pip install faster-whisper soundcard` OK on helper venv (Python 3.14); soundcard sees speakers + loopback device.
- setup_model.py downloaded `whisper-base` (145 MB model.bin).
- Helper endpoints: start -> running true, error empty; stop -> running false; latest JSON shape OK.
- TTS playback through default speaker with loopback capture (lang auto) produced subtitle "Hello" via Whisper.
- LensTL pipeline with mock subtitle helper: debug log shows `Subtitles started (zh)` and
  `Subtitle: This is a generated subtitle test.`; process stable.
- Launcher screenshot: dark theme with new checkbox fits; existing controls/hotkeys intact.
- Clean Release build (LensTL.exe + LensTL_Launcher.exe).
- Note: installer/release not rebuilt yet.
