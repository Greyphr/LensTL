#pragma once
#include <windows.h>
#include <unknwn.h>

#include <string>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Ocr.h>

#include "types.h"

// Wraps the built-in Windows OCR engine (Windows.Media.Ocr).
class OcrReader {
public:
    // languageTag e.g. "zh-Hans-CN". On failure, `err` explains what to install.
    bool Init(const std::wstring& languageTag, std::wstring& err);

    // Returns text lines with bounding boxes in frame-local pixels.
    std::vector<OcrLine> Read(const Frame& frame);

private:
    winrt::Windows::Media::Ocr::OcrEngine engine_{nullptr};
};
