# LensTL - Build / install fix (2026-12-18)

## What was done
- Configured and built the LensTL codebase on Windows using the locally installed Visual Studio 2026 (v18) toolchain.
- Build toolchain used:
  - CMake: C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe (cmake 4.3.1-msvc1)
  - Generator: Visual Studio 18 2026, x64
  - MSVC: 19.51.36248.0 / 14.51.36231
  - Windows SDK: 10.0.26100.0
- Produced Release executable: C:\DEV BUILD\LensTL\build\Release\LensTL.exe
- Post-build assets copied next to exe (by CMake): helper/, config.example.ini, run_lensTL.bat
- Created config.ini from config.example.ini (source root and build/Release) so it is ready to edit.

## Code fixes required to compile on this toolchain
1. CMakeLists.txt
   - Changed C++ standard from C++17 to C++20 (CMAKE_CXX_STANDARD 20).
   - Reason: MSVC/STL in this VS 2026 install rejects the deprecated <experimental/coroutine> path pulled in by C++/WinRT under C++17; C++20 uses the standard coroutine support.

2. src/ocr.cpp
   - Removed `using namespace winrt::Windows::Media::Ocr;`.
   - Qualified WinRT OCR types explicitly (winrt::Windows::Media::Ocr::OcrEngine, etc.) and used ::OcrLine for the project's own OcrLine struct.
   - Reason: OcrLine was ambiguous between the project's OcrLine (src/types.h) and winrt::Windows::Media::Ocr::OcrLine. The namespace using-directive also contributed to the deprecated coroutine-header compile error on this toolchain.

## How to run
1. (Optional, for offline translation/default mode) Run C:\DEV BUILD\LensTL\build\Release\helper\setup_helper.bat once.
   - Requires Python 3.11/3.12 per README (system currently has Python 3.14.6 available; wheel compatibility for ctranslate2/torch/sentencepiece should be verified).
   - Downloads/converts the Opus-MT zh->en model (internet needed once).
2. Edit C:\DEV BUILD\LensTL\build\Release\config.ini as needed.
3. Start the game in borderless/windowed fullscreen, then run C:\DEV BUILD\LensTL\build\Release\run_lensTL.bat (starts helper + LensTL).
   - Or run LensTL.exe directly if using provider = deepl.

## Notes / not done
- Did not run the offline helper setup (model download) or launch the app (requires Windows desktop/game context).
- Did not commit (workspace is not a git repo).
- Build completed successfully; no runtime verification performed.
