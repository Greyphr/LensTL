# LensTL

Live on-screen overlay translator for Windows. It watches the screen, finds Chinese text with
Windows' built-in OCR, translates it (offline by default, or with DeepL), and draws a solid black box
with the English text over the original. When the page changes, old boxes disappear immediately and new ones appear.

> **Status:** this code was written without being compiled or run (no Windows toolchain was
> available when it was generated). Expect to fix a few small compile errors on the first build.

## Requirements

- Windows 10 version 2004 (build 19041) or newer
- Visual Studio 2022 (or 2019) with **Desktop development with C++** and a Windows 10/11 SDK >= 10.0.19041
- CMake 3.20+
- Windows language pack **Chinese (Simplified)** with the *Optical character recognition* feature
  (Settings > Time & language > Language & region > Add a language)
- **Offline mode (default):** Python 3.11 or 3.12 from python.org (tick "Add python.exe to PATH"), about 1-2 GB of
  free disk space for the one-time model download and conversion
- **Or DeepL mode:** a DeepL API key and `provider = deepl` in `config.ini`
- Your game in **borderless / windowed fullscreen**

## Build

```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Or open the folder in Visual Studio ("Open a local folder") and build `LensTL`.

## Run

1. After building, copy the whole output folder (the one containing `LensTL.exe`, `helper`, and `run_lensTL.bat`)
   somewhere permanent, e.g. `C:\LensTL`, so a clean build can't delete the model.
2. Copy `config.example.ini` to `config.ini` in that folder. The default is `provider = local`.
3. **One time only:** double-click `helper\setup_helper.bat`. It creates a Python environment, installs packages and
   downloads and converts the translation model. It needs internet once; after that, translation is fully offline.
4. Start the game in borderless/windowed mode, then double-click **`LensTL_Launcher.exe`**. Click **Start** to launch
   the helper (silently, in the background) and LensTL; click **Stop** to stop both. Closing the launcher window keeps
   everything running — it stays in the system tray with a right-click menu (Show / Start / Stop / Exit). LensTL is
   stopped automatically when it quits (e.g. `CTRL+ALT+Q`).
   Alternatively, `run_lensTL.bat` still works and does the same from a console window.
5. **Choose where translations show up** in the launcher's **Show translations over** dropdown:
   - **Full screen (whole monitor)** — the overlay can translate anywhere on the monitor (default).
   - **An open application** (e.g. your game) — LensTL covers only that app's window, moves/resizes its
     overlay with the window, and only shows translations while that app is in the foreground
     (it clears/hides them when another app is in front). The list updates with **Refresh**.
     The launcher passes `--target-hwnd=<hwnd>` to `LensTL.exe` for this mode.

Display options in the launcher (saved in `launcher.ini` and passed to `LensTL.exe`):
- **Auto-fit font to the text box** (default) — the font shrinks (down to `min_font_px`) to stay inside the original
  OCR box so the box doesn't grow and block the screen. Uncheck to use a fixed **Font size** (10–48 px) instead;
  the box then grows to fit the text.
- **Background opacity** (0–100%, default 75%) — makes the black background of the text boxes translucent.
These can also be set in `config.ini` under `[overlay]` (`auto_font_size`, `font_px`, `bg_opacity`), or overridden
per launch with `--auto-font=<0|1> --font-px=<px> --bg-opacity=<pct>`.

To use DeepL instead, set `provider = deepl` in `config.ini`, add your key under `[deepl]`, and start
`LensTL.exe` directly.

## Install on another PC (no Visual Studio, Python, or preinstalled model needed)

**Easiest: send the single installer `dist\LensTL_Setup_<version>.exe` (NSIS, Electron-installer style).**

- The friend runs the setup exe (no admin needed to install; installs per-user to
  `%LOCALAPPDATA%\Programs\LensTL`, creates Desktop + Start Menu shortcuts, registers in Settings > Apps with an
  uninstaller). The offline model is bundled, so no model download is needed.
- On the last page the installer starts **LensTL Launcher**. The launcher checks dependencies; if anything is
  missing it shows `Missing: ... Click Setup / Repair to install.` and disables Start.
- Click **Setup / Repair** → accept the UAC prompt (needed for the Chinese OCR language and VC++ runtime). It installs
  the missing pieces (internet needed once), then the status becomes "Setup complete. Click Start to launch LensTL."
- Uninstall later from Settings > Apps > LensTL, or the Start Menu "Uninstall LensTL" shortcut.

Build the installer (requires NSIS — the script installs it with winget if it isn't present):

```powershell
powershell -ExecutionPolicy Bypass -File installer\make_installer.ps1 -Version 1.0.0
```

(If you'd rather not use an installer: zip the Release folder / use `dist\LensTL_portable.zip` — `Setup.bat` and the
launcher's **Setup / Repair** button do the same dependency setup.)

The built Release folder is self-contained for running: `LensTL.exe` and `LensTL_Launcher.exe` are compiled
binaries with the **MSVC runtime linked statically**, so the target PC does not need Visual Studio, a compiler, or
the Visual C++ redistributable for them.

The installer (`install_lensTl.ps1`, self-elevates via UAC) checks and installs:

1. **Chinese (Simplified) OCR language** (`Language.Basic~~~zh-CN` + `Language.OCR~~~zh-CN`) via Windows
   `Add-WindowsCapability` — needs admin and internet (Windows Update).
2. **Microsoft Visual C++ 2015–2022 x64 runtime** if missing (required by the Python wheels) — downloads
   `vc_redist.x64.exe` and installs silently.
3. **Python 3 + offline helper**: uses an existing Python, or installs Python 3.12 (winget, fallback python.org
   installer); creates `helper\.venv`, installs `helper\requirements.txt`, and runs `helper\setup_model.py`
   (downloads/converts the Opus-MT model + tokenizer) when missing.
4. Creates `config.ini` from `config.example.ini` if missing.

Internet is needed once during setup; afterwards LensTL runs fully offline. Progress is written to `install_log.txt`
next to the exes. To only see what is missing without installing anything:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File install_lensTl.ps1 -CheckOnly
```

Then start `LensTL_Launcher.exe` and click **Start**. (The exes are unsigned, so SmartScreen may ask you to confirm
the first launch.)

Default hotkeys (change them in the launcher's **Hotkeys** tab, or in `config.ini` for LensTL-only use):

| Action | Default | Handled by |
|---|---|---|
| Start LensTL (helper + overlay) | `CTRL+ALT+S` | LensTL Launcher (works even while hidden in the tray) |
| Stop LensTL (helper + overlay) | `CTRL+ALT+X` | LensTL Launcher |
| Toggle overlay on/off | `CTRL+ALT+T` | LensTL |
| Force a rescan now | `CTRL+ALT+R` | LensTL |
| Quit LensTL | `CTRL+ALT+Q` | LensTL |

In the launcher: open the **Hotkeys** tab, click a box and press the key combination you want (Esc/Backspace clears
it). Hotkeys are saved in `launcher.ini` (`[hotkeys]`); Start/Stop apply immediately, and the overlay hotkeys are
passed to `LensTL.exe` when it starts (`--hk-toggle=`, `--hk-refresh=`, `--hk-quit=`). Each action must use a
different combination.

If something goes wrong (bad key, quota, network), a small red status line appears in the
top-left corner of the overlay.

**Troubleshooting text that isn't translated:** every run writes `LensTL_debug.log` next to `LensTL.exe`
(overwritten on each Start, ~4 MB cap; set `LENSTL_DEBUG_LOG=0` to disable). It records the raw lines Windows OCR
returned, the grouped blocks, and the translations (or the translator error) — so you can see whether the text was
not recognised by OCR, dropped, or failed to translate. Example: the WeGame launcher button `开始下载` is recognised
as a 64x16 line and translated to "Start Downloading".

## How it works

```
ScreenCapture (GDI BitBlt)  ->  change detection  ->  OcrReader (Windows.Media.Ocr)
      ->  GroupLines (merge lines into paragraphs)  ->  Translator (cached HTTP client)
      ->  Overlay (click-through topmost window, black box + English text)

Translator  ->  helper/server.py (offline Opus-MT zh->en via CTranslate2, CPU int8)   [default]
            ->  DeepL REST API                                                       [optional]
```

| File | Job |
|---|---|
| `src/main.cpp` | Startup, monitor selection, hotkeys, message loop |
| `launcher/launcher.cpp` | `LensTL_Launcher.exe`: Start/Stop window, app target selector, dependency check + Setup / Repair, system tray icon |
| `installer/install_lensTl.ps1` | Dependency checker/installer (OCR language, VC++ runtime, Python + helper env + model) |
| `installer/Setup.bat` | Double-click wrapper that runs the installer |
| `installer/lensTL_installer.nsi` / `make_installer.ps1` | NSIS script + build script producing `dist\LensTL_Setup_<ver>.exe` |
| `src/config.*` | Reads `config.ini` |
| `src/capture.*` | Screenshot of the monitor/region |
| `src/ocr.*` | Windows OCR wrapper, splits lines at large gaps |
| `src/grouping.*` | Merges stacked lines into one paragraph before translating |
| `src/translator.*` | HTTP client (local helper or DeepL) with batching and cache |
| `helper/server.py` | Offline translation server (localhost, CTranslate2 + Opus-MT) |
| `helper/setup_model.py` | One-time model download + conversion |
| `src/overlay.*` | The transparent overlay window and drawing |
| `src/pipeline.*` | Worker thread tying everything together |
| `src/frame_utils.h` | Pixel sampling / change detection, CJK helpers |

Key design points:

- The overlay uses `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`, so the screen capture never
  sees the English boxes; OCR always reads the original game pixels.
- Transparency uses a colour key (magenta) on a layered window, and the window is click-through,
  so the game keeps all mouse/keyboard input.
- A box is removed the moment the pixels under it change, before OCR/DeepL finish.

## Known limitations / next steps

- **Capture backend:** GDI `BitBlt` is simple but not the fastest, and a few games render in ways it
  can't see (you'd get a black capture). The `ScreenCapture` interface is meant to be swapped for
  DXGI Desktop Duplication or Windows.Graphics.Capture.
- **Offline quality:** the default Opus-MT model is small and fast and runs on the CPU, so it doesn't use the
  game's GPU, but it is weaker than DeepL on long, idiomatic or context-heavy dialogue and will
  mangle names and game terms. The helper translates sentence by sentence for better results. Swapping in a bigger model
  (e.g. an LLM) would improve quality at the cost of speed and GPU load.
- **Latency:** OCR and the translation call run on one worker thread. Splitting translation onto its own thread
  would let the next scan start while a request is in flight.
- **OCR quality:** Windows OCR works best on clean, horizontal text. Small or stylised fonts may need
  upscaling before OCR (not implemented), or a different OCR engine behind `OcrReader`.
- **Vertical Chinese text** and text over busy animated backgrounds will be unreliable.
- **Exclusive fullscreen** games will not show the overlay. Use borderless/windowed fullscreen.
- Use `[capture] region_*` to scan only the dialogue/menu area for much better performance.
- `config.ini` comments must be on their own line (start with `;`).
- If you use DeepL, check its terms/pricing: every new piece of text counts toward your character quota.
- The helper only listens on `127.0.0.1`, so nothing is reachable from your network.
- If the first lines don't translate right after launch, the helper is still loading; LensTL retries by itself.
