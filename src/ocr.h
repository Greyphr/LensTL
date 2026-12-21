#pragma once
#include <windows.h>
#include <unknwn.h>

#include <string>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Ocr.h>

#include "language.h"
#include "types.h"

class OcrReader {
public:
    bool Init(const std::wstring& languageTag, Lang lang, std::wstring& err);
    std::vector<OcrLine> Read(const Frame& frame);

private:
    winrt::Windows::Media::Ocr::OcrEngine engine_{nullptr};
    Lang lang_ = Lang::Zh;
};
