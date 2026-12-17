#pragma once
#include <windows.h>
#include <unknwn.h>

#include <string>
#include <unordered_map>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Web.Http.h>

// HTTP translation client. Talks to either:
//   - the local offline helper (helper/server.py), or
//   - the DeepL REST API.
// Both use the same JSON shape ({"text":[...]} -> {"translations":[{"text":...}]}),
// so one class serves both. Results are cached so the same text is never sent twice.
class Translator {
public:
    // `apiKey` empty = local helper (no Authorization header is sent).
    Translator(const std::wstring& endpoint, const std::wstring& apiKey,
               const std::wstring& sourceLang, const std::wstring& targetLang);

    // `out` gets one translation per input, same order. Returns false and fills `err` on failure.
    bool Translate(const std::vector<std::wstring>& in, std::vector<std::wstring>& out, std::wstring& err);

private:
    winrt::Windows::Web::Http::HttpClient client_;
    std::wstring endpoint_;
    std::wstring source_;
    std::wstring target_;
    bool local_;
    std::unordered_map<std::wstring, std::wstring> cache_;
};
