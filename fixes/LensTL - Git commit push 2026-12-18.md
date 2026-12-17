# LensTL - Git commit & push (2026-12-18)

## What was done
- Initialized git repo in `C:\DEV BUILD\LensTL` (was not a git repo).
- Added `.gitignore` to exclude build/output and local artifacts:
  - /build/, /out/, config.ini, helper/.venv/, helper/model/, helper/tokenizer/, __pycache__/, *.pyc, .vs/, *.user, *.suo
- Set remote `origin` to https://github.com/Greyphr/LensTL.git (branch `main`).
- Committed and pushed source code.

## Commit
- `9a2aae6` (main, origin/main) "Initial LensTL codebase (Windows overlay translator)"
- Includes: CMakeLists.txt, README.md, config.example.ini, run_lensTL.bat, helper/*, src/*, resources/*, .gitignore
- Excludes: build outputs, local config.ini, helper model/venv/tokenizer.

## Notes
- Remote appeared empty before push (`git ls-remote` returned no heads). First push attempt returned a ref-lock error; retry succeeded and upstream is set (`main -> origin/main`).
- Working tree clean after push.
