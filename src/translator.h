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
               const std::wstring& sourceLang, const std::wstring& targetLang,
               const std::wstring& localEndpoint = L"http://127.0.0.1:8765/translate");

    bool Translate(const std::vector<std::wstring>& in, std::vector<std::wstring>& out, std::wstring& err);

    // Auto subtitles (served by the local helper): start/stop speech-to-English subtitles, poll latest line.
    bool StartSubtitles(const std::wstring& lang, std::wstring& err);
    void StopSubtitles();
    bool FetchSubtitle(int& seq, std::wstring& text, int& ageMs, std::wstring& err);

private:
    winrt::Windows::Web::Http::HttpClient client_;
    std::wstring endpoint_;
    std::wstring source_;
    std::wstring target_;
    bool local_;
    std::unordered_map<std::wstring, std::wstring> cache_;
    std::filesystem::path memoryFile_;
    std::wstring subtitleBase_;
};
