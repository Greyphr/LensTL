#include "translator.h"

#include <algorithm>

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.Headers.h>

#include "memory_store.h"

using namespace winrt::Windows::Data::Json;
using namespace winrt::Windows::Web::Http;
using winrt::Windows::Foundation::Uri;
using winrt::Windows::Storage::Streams::UnicodeEncoding;

namespace {

constexpr size_t BATCH_SIZE = 50;
constexpr size_t MAX_CACHE_ENTRIES = 50000;

std::wstring StatusMessage(int status) {
    switch (status) {
        case 403: return L"invalid API key";
        case 429: return L"rate limited";
        case 456: return L"quota exceeded";
        case 500: case 502: case 503: return L"server error";
        default:  return L"HTTP " + std::to_wstring(status);
    }
}

// Next to LensTL.exe. Offline and DeepL (per target language) are remembered separately.
std::filesystem::path MemoryFile(bool local, const std::wstring& source, const std::wstring& target) {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    // Chinese keeps the old file names. Other languages get their own, as Japanese shares characters with Chinese.
    const std::wstring lang = (source == L"ZH" || source.empty()) ? L"" : L"_" + source;
    const std::wstring name = local ? L"LensTL_memory_offline" + lang + L".tsv"
                                    : L"LensTL_memory_deepl_" + target + lang + L".tsv";
    return std::filesystem::path(exe).parent_path() / name;
}

}  // namespace

Translator::Translator(const std::wstring& endpoint, const std::wstring& apiKey,
                       const std::wstring& sourceLang, const std::wstring& targetLang,
                       const std::wstring& localEndpoint)
    : endpoint_(endpoint), source_(sourceLang), target_(targetLang), local_(apiKey.empty()) {
    subtitleBase_ = localEndpoint;
    const std::wstring suffix = L"/translate";
    if (subtitleBase_.size() >= suffix.size() &&
        subtitleBase_.compare(subtitleBase_.size() - suffix.size(), suffix.size(), suffix) == 0) {
        subtitleBase_.resize(subtitleBase_.size() - suffix.size());
    }
    while (!subtitleBase_.empty() && subtitleBase_.back() == L'/') subtitleBase_.pop_back();
    if (!apiKey.empty()) {
        client_.DefaultRequestHeaders().TryAppendWithoutValidation(
            L"Authorization", winrt::hstring(L"DeepL-Auth-Key " + apiKey));
    }

    memoryFile_ = MemoryFile(local_, source_, target_);
    for (const auto& [src, text] : LoadMemory(memoryFile_)) {
        try {
            cache_[std::wstring(winrt::to_hstring(src))] = std::wstring(winrt::to_hstring(text));
        } catch (winrt::hresult_error const&) {
            // Skip a damaged entry.
        }
    }
}

bool Translator::Translate(const std::vector<std::wstring>& in, std::vector<std::wstring>& out,
                           std::wstring& err) {
    out.assign(in.size(), L"");

    std::vector<size_t> pending;
    for (size_t i = 0; i < in.size(); ++i) {
        auto it = cache_.find(in[i]);
        if (it != cache_.end()) {
            out[i] = it->second;
        } else {
            pending.push_back(i);
        }
    }
    if (pending.empty()) return true;

    for (size_t start = 0; start < pending.size(); start += BATCH_SIZE) {
        const size_t end = std::min(start + BATCH_SIZE, pending.size());
        try {
            JsonArray texts;
            for (size_t k = start; k < end; ++k) {
                texts.Append(JsonValue::CreateStringValue(winrt::hstring(in[pending[k]])));
            }
            JsonObject body;
            body.SetNamedValue(L"text", texts);
            body.SetNamedValue(L"target_lang", JsonValue::CreateStringValue(winrt::hstring(target_)));
            if (!source_.empty()) {
                body.SetNamedValue(L"source_lang", JsonValue::CreateStringValue(winrt::hstring(source_)));
            }

            HttpStringContent content(body.Stringify(), UnicodeEncoding::Utf8, L"application/json");
            HttpResponseMessage resp = client_.PostAsync(Uri(winrt::hstring(endpoint_)), content).get();

            const int status = static_cast<int>(resp.StatusCode());
            if (status != 200) {
                err = StatusMessage(status);
                return false;
            }

            JsonObject root = JsonObject::Parse(resp.Content().ReadAsStringAsync().get());
            JsonArray translations = root.GetNamedArray(L"translations");
            if (translations.Size() != end - start) {
                err = L"unexpected response";
                return false;
            }
            for (uint32_t k = 0; k < translations.Size(); ++k) {
                std::wstring t = translations.GetObjectAt(k).GetNamedString(L"text").c_str();
                out[pending[start + k]] = t;
                if (cache_.size() >= MAX_CACHE_ENTRIES) {
                    cache_.clear();
                    std::error_code ec;
                    std::filesystem::remove(memoryFile_, ec);
                }
                if (t.empty()) continue;
                const std::wstring& src = in[pending[start + k]];
                const bool isNew = cache_.find(src) == cache_.end();
                cache_[src] = t;
                if (isNew) SaveMemory(memoryFile_, winrt::to_string(src), winrt::to_string(t));
            }
        } catch (winrt::hresult_error const& e) {
            err = local_ ? L"helper unreachable: " + std::wstring(e.message().c_str())
                         : L"request failed: " + std::wstring(e.message().c_str());
            return false;
        }
    }
    return true;
}

bool Translator::StartSubtitles(const std::wstring& lang, std::wstring& err) {
    try {
        JsonObject body;
        body.SetNamedValue(L"lang", JsonValue::CreateStringValue(winrt::hstring(lang)));
        HttpStringContent content(body.Stringify(), UnicodeEncoding::Utf8, L"application/json");
        HttpResponseMessage resp =
            client_.PostAsync(Uri(winrt::hstring(subtitleBase_ + L"/subtitles/start")), content).get();
        const int status = static_cast<int>(resp.StatusCode());
        if (status != 200) {
            err = L"HTTP " + std::to_wstring(status);
            return false;
        }
        return true;
    } catch (winrt::hresult_error const& e) {
        err = std::wstring(e.message().c_str());
        return false;
    }
}

void Translator::StopSubtitles() {
    try {
        HttpStringContent content(L"{}", UnicodeEncoding::Utf8, L"application/json");
        client_.PostAsync(Uri(winrt::hstring(subtitleBase_ + L"/subtitles/stop")), content).get();
    } catch (winrt::hresult_error const&) {
    }
}

bool Translator::FetchSubtitle(int& seq, std::wstring& text, int& ageMs, std::wstring& err) {
    try {
        // Cache-busting query parameter: WinRT HttpClient can otherwise cache GET responses.
        const std::wstring url = subtitleBase_ + L"/subtitles/latest?t=" + std::to_wstring(GetTickCount64());
        HttpResponseMessage resp = client_.GetAsync(Uri(winrt::hstring(url))).get();
        const int status = static_cast<int>(resp.StatusCode());
        if (status != 200) {
            err = L"HTTP " + std::to_wstring(status);
            return false;
        }
        JsonObject root = JsonObject::Parse(resp.Content().ReadAsStringAsync().get());
        seq = static_cast<int>(root.GetNamedNumber(L"seq", 0));
        text = root.GetNamedString(L"text", L"").c_str();
        ageMs = static_cast<int>(root.GetNamedNumber(L"age_ms", -1));
        return true;
    } catch (winrt::hresult_error const& e) {
        err = std::wstring(e.message().c_str());
        return false;
    }
}
