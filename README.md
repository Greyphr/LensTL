# LensTL

Live on-screen overlay translator for Windows. It watches the screen (or one selected app window), finds Chinese
text with Windows' built-in OCR, translates it (offline by default, or with DeepL), and draws a translucent black
box with the English text over the original. When the page changes, old boxes disappear immediately and new ones
appear. Text boxes are automatically sized/widened (or the font shrunk) so the English translation is never cut off.

## Game languages

Chinese, Japanese, German and Russian, all translated into English. Pick one under **Language** in the
launcher (when running `LensTL.exe` directly without the launcher, set `[ocr] source = zh|ja|de|ru` in
`config.ini`), then run **Setup / Repair** once to get the OCR packs and models (it installs all four languages).
German uses the same letters as English, so English can't be filtered out before translating; text the
translator returns unchanged is not covered.

## Features

- **Offline translation by default** — Chinese, Japanese, German and Russian → English with Opus-MT via CTranslate2
  on the CPU (no API key, keeps the GPU free for the game); optional **DeepL** mode with your own API key.
- **Language selector** — pick the game's language in the launcher (or `[ocr] source` in `config.ini`).
- **Overlay modes** — translate the whole monitor, or follow one selected application window (overlay moves/resizes
  with it and only shows while that app is in the foreground).
- **LensTL Launcher** — dark-themed window with Main / Hotkeys tabs, Start/Stop, **Setup / Repair** dependency
  installer, system tray, app target selector and language selector.
- **Configurable global hotkeys** — Start (`CTRL+ALT+S`), Stop (`CTRL+ALT+X`), Toggle overlay (`CTRL+ALT+T`),
  Force rescan (`CTRL+ALT+R`), Quit (`CTRL+ALT+Q`); edit them in the **Hotkeys** tab.
- **Readable output** — auto-fit or manual font size, translucent background opacity slider, boxes widen/wrap so
  English text is never clipped.
- **Chinese-only OCR filter** — English lines, icons and line look-alikes are ignored; short English names inside
  Chinese sentences are kept.
- **Translation memory** — translations are saved next to the exe and reused instantly across runs.
- **Auto subtitles from audio (experimental)** — if a video/media player/web page has no on-screen subtitles, LensTL
  can listen to the PC's audio output (WASAPI loopback), transcribe speech with Whisper and show English subtitles
  at the bottom of the overlay. Works with any player or browser; pick the player/browser in **Show translations
  over** to keep subtitles over that window, or Full screen.
- **Low latency** — 80 ms adaptive screen polling, greedy helper decoding, parallel CPU threads.
- **Easy install** — single installer with bundled model; one-time **Setup / Repair** installs Chinese OCR, VC++
  runtime and Python helper packages. Older Windows 10 builds (pre-2004) are supported via a capture fallback.

## Requirements

**To run (installed from the installer):**
- Windows 10 (64-bit) or Windows 11. **Windows 10 2004 (build 19041)+ is recommended** (flicker-free capture);
  older Windows 10 builds work in a compatibility mode that briefly hides the overlay during each screen scan
  (boxes may blink slightly and the scan interval is 250 ms). Windows 8.1/7 are not supported (Windows OCR needs Win10).
- Administrator approval and an internet connection **once** when clicking **Setup / Repair** (it installs the
  OCR language packs for Chinese, Japanese, German and Russian through Windows Update, the VC++ runtime if missing,
  the Python packages and the translation models; ~3–4 GB disk)
- **Offline mode (default):** no API key, works offline after setup (Opus-MT zh→en via CTranslate2 on the CPU)
- **Or DeepL mode (optional):** a DeepL API key and `provider = deepl` in `config.ini`
- Your game in **borderless / windowed fullscreen**

**To build from source:**
- Visual Studio 2022 (or newer) with **Desktop development with C++** and a Windows 10/11 SDK >= 10.0.19041
- CMake 3.20+
- NSIS (`winget install NSIS.NSIS`) only if you want to build the installer exe

## Install on another PC (single installer, no Visual Studio/Python needed)

Download the latest installer from the GitHub Releases page
(https://github.com/Greyphr/LensTL/releases/latest) - current release: **`LensTL_Setup_1.1.4.exe`**
(local build output: `dist\LensTL_Setup_<version>.exe`; the installer is not committed to the repository).

1. Run the setup exe — no admin needed to install. It installs per-user to `%LOCALAPPDATA%\Programs\LensTL`,
   creates Desktop + Start Menu shortcuts, registers **LensTL** in Settings > Apps (with an uninstaller), and
   bundles the offline model + tokenizer so no model download is needed.
2. On the last page it starts **LensTL Launcher**. The launcher checks dependencies; if anything is missing it shows
   `Missing: ... Click Setup / Repair to install.` and disables Start.
3. Click **Setup / Repair** → accept the UAC prompt (needed for the Chinese OCR language and VC++ runtime). It
   installs the missing pieces (internet needed once), then the status becomes
   `Setup complete. Click Start to launch LensTL.`
4. Pick your game in **Show translations over** (or leave **Full screen**) and click **Start**.
5. Uninstall later from Settings > Apps > **LensTL**, or the Start Menu "Uninstall LensTL" shortcut.

The exes are unsigned, so SmartScreen may say "Windows protected your PC" → **More info → Run anyway**.

### What Setup / Repair installs (`install_lensTl.ps1`, self-elevates via UAC)

1. **OCR languages** via Windows `Add-WindowsCapability` — Chinese (`zh-CN`), Japanese (`ja-JP`), German (`de-DE`)
   and Russian (`ru-RU`): `Language.Basic~~~<tag>` + `Language.OCR~~~<tag>` — needs admin and internet (Windows Update).
2. **Microsoft Visual C++ 2015–2022 x64 runtime** if missing (required by the Python wheels) — downloads
   `vc_redist.x64.exe` and installs silently. (LensTL's own exes link the MSVC runtime statically.)
3. **Python 3 + offline helper**: uses an existing Python, or installs Python 3.12 (winget, fallback python.org
   installer); creates `helper\.venv`, installs `helper\requirements.txt` (`ctranslate2`, `transformers`,
   `sentencepiece`, `torch`, `faster-whisper`, `soundcard`), and runs `helper\setup_model.py` for any missing
   language model/tokenizer (`helper\model`, `model-ja`, `model-de`, `model-ru` + matching `tokenizer*` folders)
   and the auto-subtitle Whisper model (`helper\whisper-base`).
4. Creates `config.ini` from `config.example.ini` if missing.

Progress is written to `install_log.txt` next to the exes. To only see what is missing without installing anything:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File install_lensTl.ps1 -CheckOnly
```

If OCR installation fails, finish pending Windows updates, restart, and click **Setup / Repair** again (or install
Settings > Time & language > Language & region > Chinese (Simplified) > Language options > **Optical character
recognition** manually).

**Portable alternative:** copy the Release folder (or use `Setup.bat` from it) — the launcher's **Setup / Repair**
button performs the same dependency setup. `run_lensTL.bat` starts the helper + LensTL from a console window.

## Build from source

```bat
cmake -B build -A x64
cmake --build build --config Release
```

(Use `-G "Visual Studio 17 2022"` if that is your Visual Studio version.) Or open the folder in Visual Studio
("Open a local folder") and build `LensTL` / `LensTL_Launcher`.

Outputs in `build\Release`: `LensTL.exe`, `LensTL_Launcher.exe`, `helper\` scripts, `install_lensTl.ps1`, `Setup.bat`,
`run_lensTL.bat`, `config.example.ini`. For running from `build\Release` during development, either click
**Setup / Repair** in the launcher or run `helper\setup_helper.bat` once (needs Python; creates `.venv` + model).

Build the installer (NSIS; the script installs it via winget if missing):

```powershell
powershell -ExecutionPolicy Bypass -File installer\make_installer.ps1 -Version 1.1.4
```

This stages `build\Release` (exes, scripts, model + tokenizer, README; **not** `.venv`) and writes
`dist\LensTL_Setup_<version>.exe`.

## Using LensTL Launcher

Double-click **`LensTL_Launcher.exe`**. Closing the window keeps everything running in the system tray (right-click
the tray icon for Show / Start / Stop / Setup / Exit). LensTL is stopped automatically when it quits (e.g. `Quit`
hotkey).

**Main tab**
- **Show translations over:**
  - **Full screen (whole monitor)** — the overlay can translate anywhere on the monitor (default).
  - **An open application** (e.g. your game) — LensTL covers only that app's window, moves/resizes its overlay
    with the window, and only shows translations while that app is in the foreground (it clears/hides them when
    another app is in front). The list updates with **Refresh**. Passed to LensTL as `--target-hwnd=<hwnd>`.
- **Start / Stop / Setup / Repair** — Start launches the translation helper silently (no console) and then LensTL;
  Stop stops both.
- **Auto-fit font to the text box** (default on) — picks the largest font that fits the original OCR box on one
  line; if the English text doesn't fit, the box widens (up to ~⅓ of the overlay width, using at most the normal
  font size) and wraps only if still too long. Uncheck to use the fixed **Font size** slider (10–48 px); the box
  grows horizontally/vertically as needed so text is never clipped.
- **Background opacity** (0–100%, default 75%) — translucent black background behind the text.
- **Auto subtitles from audio (speech to English)** — when checked, the helper captures the default audio output
  (loopback), transcribes speech in the selected **Language** with `faster-whisper` (`base` model, bundled in
  `helper\whisper-base` by Setup) and translates it to English. The subtitle line is drawn bottom-center of the
  overlay (target app window or full screen) and stays for ~6 seconds. If on-screen text is being translated by OCR
  (e.g. the video already has Chinese subtitles), the OCR translation takes priority and audio subtitles are hidden
  until the screen has had no OCR text changes for 2.5 seconds. Requires the `faster-whisper` + `soundcard`
  packages (installed by **Setup / Repair**; `requirements.txt`) and an active audio output device.

Launcher settings are saved in `launcher.ini` next to the exe and passed to LensTL via
`--auto-font=<0|1> --font-px=<px> --bg-opacity=<pct> --scan-ms=80 --hk-toggle=... --hk-refresh=... --hk-quit=...`.
The launcher uses a fast 80 ms screen-check interval for low latency; `config.ini [capture] scan_interval_ms`
(default 80) is used when starting `LensTL.exe` directly. Overlay defaults can also be set in `config.ini` under
`[overlay]` (`auto_font_size`, `font_px`, `min_font_px`, `max_font_px`, `padding_px`, `bg_opacity`).

The offline helper (`helper/server.py`) translates with greedy decoding by default and up to 8 CPU threads.
Environment overrides: `LENSTL_BEAM_SIZE` (default `1`; `2` = slightly better quality, slower),
`LENSTL_THREADS` (default `min(8, cpu_count)`), `LENSTL_PORT` (default `8765`),
`LENSTL_DEVICE` (`cpu` default or `cuda`).

**Hotkeys tab**
Click a box and press the key combination you want (Esc / Backspace / Delete clears it). Hotkeys are saved in
`launcher.ini` (`[hotkeys]`). Start/Stop apply immediately; the overlay hotkeys are passed to LensTL when it starts.
Each action must use a different combination.

| Action | Default | Handled by |
|---|---|---|
| Start LensTL (helper + overlay) | `CTRL+ALT+S` | LensTL Launcher (works even while hidden in the tray) |
| Stop LensTL (helper + overlay) | `CTRL+ALT+X` | LensTL Launcher |
| Toggle overlay on/off | `CTRL+ALT+T` | LensTL |
| Force a rescan now | `CTRL+ALT+R` | LensTL |
| Quit LensTL | `CTRL+ALT+Q` | LensTL |

`config.ini [hotkeys]` is still used when running `LensTL.exe` directly without the launcher.

**DeepL instead of offline mode:** set `provider = deepl` in `config.ini`, add your key under `[deepl]`
(keys ending in `:fx` use the free endpoint automatically), and start `LensTL.exe` directly (or via the launcher).

If something goes wrong (bad key, quota, network), a small red status line appears in the top-left corner of the
overlay.

**Troubleshooting text that isn't translated:** every run writes `LensTL_debug.log` next to `LensTL.exe`
(overwritten on each Start, ~4 MB cap; set `LENSTL_DEBUG_LOG=0` to disable). It records the raw lines Windows OCR
returned, the grouped blocks, and the translations (or the translator error) — so you can see whether the text was
not recognised by OCR, dropped, or failed to translate.

## How it works

```
ScreenCapture (GDI BitBlt)  ->  change detection  ->  OcrReader (Windows.Media.Ocr)
      ->  SourceParts (keep only game text)     ->  GroupLines (merge lines into paragraphs)
      ->  Translator (memory + HTTP cache)         ->  Overlay (click-through layered window,
                                                        translucent box + English text)

Translator  ->  LensTL_memory_*.tsv (saved translations, instant)
            ->  helper/server.py (offline Opus-MT zh->en via CTranslate2, CPU int8)   [default]
            ->  DeepL REST API                                                       [optional]
```

| File | Job |
|---|---|
| `src/main.cpp` | Startup, monitor selection, hotkeys, command-line overrides, message loop |
| `launcher/launcher.cpp` | `LensTL_Launcher.exe`: Main + Hotkeys tabs, app target selector, Start/Stop, dependency check + Setup / Repair, global hotkeys, system tray icon |
| `installer/install_lensTl.ps1` | Dependency checker/installer (OCR language, VC++ runtime, Python + helper env + model) |
| `installer/Setup.bat` | Double-click wrapper that runs the installer |
| `installer/lensTL_installer.nsi` / `make_installer.ps1` | NSIS script + build script producing `dist\LensTL_Setup_<ver>.exe` |
| `src/config.*` | Reads `config.ini`, parses hotkeys |
| `src/capture.*` | Screenshot of the monitor/region |
| `src/ocr.*` | Windows OCR wrapper, splits lines at large gaps |
| `src/language_filter.h` | Keeps only the game-language parts of OCR lines |
| `src/language.h` | Supported game languages (Chinese, Japanese, German, Russian) |
| `src/grouping.*` | Merges stacked lines into one paragraph before translating |
| `src/translator.*` | HTTP client (local helper or DeepL) with batching and cache |
| `src/memory_store.h` | Loads/saves persistent translation memory (`LensTL_memory_*.tsv`) |
| `helper/server.py` | Offline translation server (localhost, CTranslate2 + Opus-MT) + subtitle endpoints |
| `helper/subtitles.py` | Auto subtitle generator: WASAPI loopback audio → faster-whisper speech-to-English |
| `helper/setup_model.py` | One-time model download + conversion |
| `src/overlay.*` | The transparent overlay window, per-pixel alpha drawing, text layout/wrapping |
| `src/pipeline.*` | Worker thread tying everything together (incl. following a target window) |
| `src/frame_utils.h` | Pixel sampling / change detection, CJK helpers |
| `fixes/` | Dated notes for each fix/update |

Key design points:

- On Windows 10 2004+ the overlay uses `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`, so screen capture never
  sees the English boxes; OCR always reads the original game pixels. On older Windows 10 builds (where that flag
  doesn't exist) LensTL falls back to hiding the overlay for each grab (`DwmFlush` + `BitBlt` + show again).
  `LENSTL_LEGACY_CAPTURE=1` forces this compatibility mode for testing.
- Transparency uses per-pixel alpha (`UpdateLayeredWindow`) on a click-through layered window, so boxes can be
  translucent and the game keeps all mouse/keyboard input.
- Translation boxes are measured before drawing: the font shrinks to fit the original box, otherwise the box widens
  (and wraps if needed) and is clamped on-screen — English text is never clipped.
- OCR lines are filtered down to the game language (`src/language_filter.h`, `src/language.h`):
  - Chinese/Japanese: English-only lines and icon/line look-alikes are dropped; short English names inside a
    sentence (up to 12 letters, e.g. `打开 Steam 客户端`) are kept. Japanese keeps kanji + kana; Russian keeps words
    that are mostly Cyrillic (mixing Latin look-alikes is tolerated).
  - German shares letters with English, so lines can't be filtered before translating; instead, blocks whose
    translation is unchanged from the source (`SameText`) are not covered by the overlay.
  - German/Russian lines merged from stacked OCR lines are joined with spaces (trailing `-` is de-hyphenated).
- Translations are remembered across runs next to `LensTL.exe` — `LensTL_memory_offline.tsv` for Chinese, and
  `LensTL_memory_offline_JA.tsv` / `_DE.tsv` / `_RU.tsv` for the other languages (DeepL:
  `LensTL_memory_deepl_<target>[_<lang>].tsv`). Up to 50,000 entries per file, UTF-8 `source<TAB>translation`
  lines. Previously seen text is translated instantly from memory, even before/without the helper. Delete the file
  to clear the saved translations.
- A box is removed the moment the pixels under it change, before OCR/translation finish.
- The scan loop paces adaptively: it waits only for whatever is left of the scan interval after OCR/translation
  finish, so a slow frame doesn't add a fixed delay before the next scan.
- In app-target mode the capture area and overlay follow the selected window's client area; translations are only
  captured/shown while that app is in the foreground.

## Known limitations / next steps

- **Capture backend:** GDI `BitBlt` is simple but not the fastest, and a few games render in ways it can't see
  (you'd get a black capture). `ScreenCapture` can be swapped for DXGI Desktop Duplication or Windows.Graphics.Capture.
- **Offline quality:** the default Opus-MT model is small and fast and runs on the CPU (keeps the GPU free for the
  game), but it is weaker than DeepL on long, idiomatic or context-heavy dialogue and will mangle names and game
  terms. The helper translates sentence by sentence for better results. Swapping in a bigger model (e.g. an LLM)
  would improve quality at the cost of speed and GPU load.
- **Latency:** OCR and the translation call run on one worker thread (typically ~0.3–0.6 s end-to-end after a
  screen change, depending on how much text is on screen). Splitting translation onto its own thread would let the
  next scan start while a request is in flight.
- **OCR quality:** Windows OCR works best on clean, horizontal text. Small or stylised fonts may be missed or
  misread (e.g. 开 → 分), and coloured backgrounds can reduce accuracy. If OCR misreads an English-only label as a
  single non-look-alike Chinese character, the filter can let it through (e.g. "Start Game" → 戊 → "E.").
- **Translation memory:** each `LensTL_memory_*.tsv` grows up to 50,000 entries and is then cleared automatically;
  delete the file next to `LensTL.exe` to reset saved translations. Empty translations are not saved.
- **Auto subtitles:** experimental — audio is processed in ~3.5 s chunks, so subtitles appear a few seconds after
  speech and may miss very short phrases; accuracy depends on the small `base` Whisper model and background
  music/noise. It captures system audio output (not microphone) from the default speaker; subtitles are hidden
  while OCR translations are active. Set `LENSTL_SUB_CHUNK_SEC` / `LENSTL_WHISPER_MODEL` in the helper environment
  to tune.
- **German filtering:** because German and English share the Latin alphabet, English text on screen is still sent
  to the German→English model; it is only hidden if the model returns it unchanged (same letters/numbers ignoring
  case and punctuation). Slightly altered English output could still be shown. `min_cjk_chars` is not used for
  German/Russian (lines need at least 2 letters).
- **Vertical Chinese text** and text over busy animated backgrounds will be unreliable.
- **Exclusive fullscreen** games will not show the overlay. Use borderless/windowed fullscreen.
- **Older Windows 10 builds (before 2004):** no `WDA_EXCLUDEFROMCAPTURE`, so the overlay is hidden briefly during
  each screen capture (`DwmFlush` + `BitBlt`); translation boxes may blink slightly and the scan interval is at
  least 250 ms. `LensTL_debug.log` starts with `legacyCapture=1` when this mode is active.
- Use `[capture] region_*` to scan only the dialogue/menu area for better performance (relative to the monitor or
  the followed app window).
- `config.ini` comments must be on their own line (start with `;`).
- If you use DeepL, check its terms/pricing: every new piece of text counts toward your character quota.
- The helper only listens on `127.0.0.1`, so nothing is reachable from your network.
- If the first lines don't translate right after launch, the helper is still loading; LensTL retries by itself.
- The app-target window handle is captured when Start is clicked; if the app restarts, click **Refresh** and pick it
  again.
- The exes and installer are unsigned (SmartScreen may warn). Setup / Repair needs admin approval + internet once.
