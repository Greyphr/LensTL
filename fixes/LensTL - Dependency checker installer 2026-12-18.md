# LensTL - Dependency checker + installer / distributable (2026-12-18)

## What was added
Made the Release folder installable on a fresh Windows PC without Visual Studio, Python, or prebuilt helper files.

1. **Static MSVC runtime** (`CMakeLists.txt`: `CMAKE_MSVC_RUNTIME_LIBRARY = MultiThreaded`):
   - `LensTL.exe` and `LensTL_Launcher.exe` no longer import VCRUNTIME140/MSVCP140 DLLs (verified with dumpbin:
     only OS DLLs). No Visual C++ redistributable / Visual Studio needed for the exes themselves.
2. **`installer/install_lensTl.ps1`** (copied next to the exes) - self-elevating checker/installer:
   - `-CheckOnly` reports OK/MISSING for each requirement and exits 0/1 (no elevation, no changes).
   - Chinese (Simplified) OCR: checks `%WINDIR%\OCR\zh-cn`; if missing runs
     `Add-WindowsCapability -Online` for `Language.Basic~~~zh-CN~0.0.1.0` and `Language.OCR~~~zh-CN~0.0.1.0`.
   - VC++ 2015-2022 x64 runtime: checks System32 `vcruntime140.dll`, `vcruntime140_1.dll`, `msvcp140.dll`;
     if missing downloads `https://aka.ms/vs/17/release/vc_redist.x64.exe` and installs `/install /quiet /norestart`.
   - Python: checks existing venv (pyvenv.cfg `home` python exists + ctranslate2/transformers/torch/sentencepiece
     in site-packages + model/tokenizer dirs + import test). If missing: finds existing Python via py launcher /
     PATH / LocalAppData; else installs Python 3.12 (winget `Python.Python.3.12`, fallback python.org installer
     3.12.10/9/8/7), recreates `helper\.venv`, pip installs `requirements.txt`, runs `setup_model.py` if model missing.
   - Creates `config.ini` from `config.example.ini` if missing.
   - Writes progress to `install_log.txt`; exit code 0/1.
3. **`installer/Setup.bat`**: double-click wrapper (runs the script, pauses at the end).
4. **Launcher integration** (`launcher/launcher.cpp`):
   - `CheckDependencies()` checks app files, OCR folder, VC runtime DLLs, helper venv (incl. pyvenv.cfg base check,
     site-packages and model/tokenizer).
   - Status line lists missing items: "Missing: ... Click Setup / Repair to install."; Start disabled until all OK.
   - New **Setup / Repair** button (and tray menu item): launches `install_lensTl.ps1` elevated via ShellExecuteEx
     `runas`, shows "Installing requirements...", polls the process, then re-checks and reports
     "Setup complete. Click Start to launch LensTL." (or still-missing list).
   - Setup/controls disabled while running; launcher window unchanged size.
5. CMake post-build copies `install_lensTl.ps1` and `Setup.bat` into the Release output.
6. `.gitignore` ignores `launcher.ini`, `LensTL_debug.log`, `install_log.txt`; README documents the new
   "Install on another PC" flow and installer behavior.

## Verified
- Release build succeeds with /MT; dumpbin dependents show only OS DLLs (no VCRUNTIME140/MSVCP140).
- `install_lensTl.ps1 -CheckOnly` on this PC: all 4 checks OK, exit 0.
- Launcher UI screenshot: Setup / Repair button shown; status "Stopped. Click Start..."; Start enabled.
- Missing-dependency simulation (copy of exes + helper scripts without `.venv`/model):
  status "Missing: helper (Python/model). Click Setup / Repair to install.", Start disabled, Setup enabled.
- Clicking Setup / Repair on the real build: elevated script ran, wrote install_log.txt (OCR/VC++/Helper already
  installed), completed in ~4s; launcher returned to enabled state with "Setup complete. Click Start to launch LensTL."

## Notes / limits
- Actually downloading Python/OCR on a clean PC was not tested end-to-end here (this PC already has everything);
  the install code paths follow the same commands that were used manually earlier in this session to install OCR
  (`Add-WindowsCapability`) and the helper (`python -m venv`, pip, setup_model.py).
- Target PC needs admin rights (UAC) and internet once for OCR/VC++/Python/model.
- Exes are unsigned; SmartScreen may warn.
