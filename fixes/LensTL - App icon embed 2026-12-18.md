# LensTL - App icon embed (2026-12-18)

## What was done
- Checked working tree: no other uncommitted user changes were present (`git status` clean) before this update.
- Wired the existing icon (`resources/lensTL.ico`, already in repo) into the app so it is actually used.

## Code/build changes
- `resources/app.rc`: added numeric ID (`#define IDI_APPICON 101`) for the icon resource.
- `CMakeLists.txt`: added `resources/app.rc` to the `LensTL` WIN32 executable so the icon is embedded in `LensTL.exe`.
- `src/main.cpp`: loads the icon via `LoadImageW(... MAKEINTRESOURCEW(IDI_APPICON) ...)` and passes it to the overlay.
- `src/overlay.h` / `src/overlay.cpp`: `Overlay::Create` accepts an `HICON`; sets `hIcon`/`hIconSm` on the window class and sends `WM_SETICON` (big/small).

## Verification
- Rebuilt Release successfully with VS 2026/CMake (`LensTL.exe` produced).

## Git
- Commit: `c25ac5d` "Embed app icon in executable and window"
- Pushed to `origin/main` (https://github.com/Greyphr/LensTL.git).
