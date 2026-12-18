# LensTL - Launcher window + tray (2026-12-18)

## What was added
New `LensTL_Launcher.exe` (Win32 C++, `launcher/launcher.cpp`, built by a new `LensTL_Launcher` CMake target, same app icon):
- Small window with status text and **Start** / **Stop** buttons.
  - Start: launches `helper\.venv\Scripts\python.exe helper\server.py` with `CREATE_NO_WINDOW` (no console), waits 5 s for the model to load, then launches `LensTL.exe`.
  - Stop: kills LensTL and the helper process tree using Windows Job Objects (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`), which also handles the venv python launcher spawning a child python.
- Runs in the background: closing the window hides it to the system tray (icon + tooltip "LensTL Launcher").
  - Tray right-click menu: Show LensTL Launcher / Start LensTL / Stop LensTL / Exit; double-click tray icon shows the window.
- Auto-detects when LensTL exits (e.g. `CTRL+ALT+Q`) and stops the helper, returning to Stopped.
- If the helper dies unexpectedly while running, the status line reports it.
- Single instance (mutex): launching it again just shows the existing window.
- Shows a setup message if `helper` env/model is missing instead of failing.

## Files touched
- `launcher/launcher.cpp` (new)
- `CMakeLists.txt` (new LensTL_Launcher target: user32, gdi32, comctl32, shell32; compiles resources/app.rc)
- `README.md` (Run section now recommends LensTL_Launcher.exe; file table entry)
- `fixes/...` (this note)

## Verification
- Built Release via VS 2026 CMake: `build\Release\LensTL_Launcher.exe`.
- Automated UI test: sent Start -> helper (port 8765) + LensTL.exe running and `/health` OK; Stop -> both gone, port closed.
- Close window -> hidden to tray while launcher/LensTL keep running; killing LensTL -> helper auto-stopped; Exit -> launcher exits.

## Notes
- `run_lensTL.bat` is still present and unchanged.
- The helper runs without a console window; use the launcher Stop button (or tray > Stop) to stop it.
