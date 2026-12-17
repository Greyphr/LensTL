# LensTL - Offline model setup PyTorch fix v2 (2026-12-18)

## Issue
After the first fix, `setup_model.py` still failed with the same `weights_only=True` / legacy zipfile pickle error.
Cause: the wrapper used `setdefault("weights_only", False)`, but newer transformers passes `weights_only=True` explicitly.

## Fix
- Changed `helper/setup_model.py` to force `kwargs["weights_only"] = False` (override explicit arg) for the trusted one-time HF model conversion.

## Deployed
- Copied fixed script to `C:\DEV BUILD\LensTL\build\Release\helper\setup_model.py`.
- Commit `939daeb` "Force weights_only=False for legacy model conversion" pushed to `origin/main`.

## User action
- Retry without reinstalling packages:
  - `cd /d "C:\DEV BUILD\LensTL\build\Release\helper"`
  - `.venv\Scripts\python.exe setup_model.py`
- Or re-run `setup_helper.bat` (works, but reinstalls packages).
