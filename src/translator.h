#pragma once
#include <windows.h>
#include <unknwn.h>

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Web.Http.h>

class Translator {
public:
    Translator(const std::wstring& endpoint, const std::wstring& apiKey,
               const std::wstring& sourceLang, const std::wstring& targetLang);

    bool Translate(const std::vector<std::wstring>& in, std::vector<std::wstring>& out, std::wstring& err);

private:
    winrt::Windows::Web::Http::HttpClient client_;
    std::wstring endpoint_;
    std::wstring source_;
    std::wstring target_;
    bool local_;
    std::unordered_map<std::wstring, std::wstring> cache_;
    std::filesystem::path memoryFile_;
};
