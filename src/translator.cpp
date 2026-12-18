#include "translator.h"

#include <algorithm>

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.Headers.h>

using namespace winrt::Windows::Data::Json;
using namespace winrt::Windows::Web::Http;
using winrt::Windows::Foundation::Uri;
using winrt::Windows::Storage::Streams::UnicodeEncoding;

namespace {

constexpr size_t BATCH_SIZE = 50;
constexpr size_t MAX_CACHE_ENTRIES = 5000;

std::wstring StatusMessage(int status) {
    switch (status) {
        case 403: return L"invalid API key";
        case 429: return L"rate limited";
        case 456: return L"quota exceeded";
        case 500: case 502: case 503: return L"server error";
        default:  return L"HTTP " + std::to_wstring(status);
    }
}

}  // namespace

Translator::Translator(const std::wstring& endpoint, const std::wstring& apiKey,
                       const std::wstring& sourceLang, const std::wstring& targetLang)
    : endpoint_(endpoint), source_(sourceLang), target_(targetLang), local_(apiKey.empty()) {
    if (!apiKey.empty()) {
        client_.DefaultRequestHeaders().TryAppendWithoutValidation(
            L"Authorization", winrt::hstring(L"DeepL-Auth-Key " + apiKey));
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
                if (cache_.size() >= MAX_CACHE_ENTRIES) cache_.clear();
                cache_[in[pending[start + k]]] = t;
            }
        } catch (winrt::hresult_error const& e) {
            err = local_ ? L"helper unreachable: " + std::wstring(e.message().c_str())
                         : L"request failed: " + std::wstring(e.message().c_str());
            return false;
        }
    }
    return true;
}
