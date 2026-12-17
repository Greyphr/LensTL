# LensTL - Offline model setup PyTorch fix (2026-12-18)

## Issue
User hit failure during `helper/setup_helper.bat` -> `setup_model.py` while converting `Helsinki-NLP/opus-mt-zh-en`:
- `torch.load` failed with `pickle.UnpicklingError: Cannot use weights_only=True with a checkpoint that is not in the zipfile format...`
- Cause: PyTorch >=2.6 defaults `torch.load(weights_only=True)`, but the HF model checkpoint is a legacy (non-zip) `pytorch_model.bin`.

## Fix
- Updated `helper/setup_model.py` to monkeypatch `torch.load` to default `weights_only=False` for this trusted one-time conversion.
- Added comment explaining why (trusted HF model, local conversion only).

## Deployed
- Copied fixed script to `C:\DEV BUILD\LensTL\build\Release\helper\setup_model.py` so the existing build output can be retried immediately.
- Commit `12677e7` "Fix offline model setup for PyTorch >=2.6" pushed to `origin/main`.

## User action
- Re-run `C:\DEV BUILD\LensTL\build\Release\helper\setup_helper.bat` (or run `python setup_model.py` inside the helper venv) to retry model conversion.
