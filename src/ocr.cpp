#include "ocr.h"

#include <algorithm>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>

#include "language_filter.h"

using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Storage::Streams;

namespace {

constexpr float SEGMENT_GAP_FACTOR = 1.5f;

}  // namespace

bool OcrReader::Init(const std::wstring& languageTag, Lang lang_in, std::wstring& err) {
    lang_ = lang_in;
    try {
        winrt::Windows::Globalization::Language lang{winrt::hstring(languageTag)};

        if (!winrt::Windows::Media::Ocr::OcrEngine::IsLanguageSupported(lang)) {
            err = L"Windows OCR does not have language '" + languageTag + L"' installed.\n\n"
                  L"Install it via Settings > Time & language > Language & region > Add a language "
                  L"(the game's language) and make sure the optional features include "
                  L"'Optical character recognition'. Then restart this app.\n\nInstalled OCR languages: ";
            for (auto const& l : winrt::Windows::Media::Ocr::OcrEngine::AvailableRecognizerLanguages()) {
                err += std::wstring(l.LanguageTag().c_str()) + L" ";
            }
            return false;
        }

        engine_ = winrt::Windows::Media::Ocr::OcrEngine::TryCreateFromLanguage(lang);
        if (!engine_) {
            err = L"Could not create an OCR engine for '" + languageTag + L"'.";
            return false;
        }
        return true;
    } catch (winrt::hresult_error const& e) {
        err = std::wstring(L"OCR init failed: ") + e.message().c_str();
        return false;
    }
}

std::vector<::OcrLine> OcrReader::Read(const Frame& f) {
    std::vector<::OcrLine> out;
    if (!engine_ || f.width <= 0 || f.height <= 0) return out;

    const uint32_t maxDim = winrt::Windows::Media::Ocr::OcrEngine::MaxImageDimension();
    if (static_cast<uint32_t>(f.width) > maxDim || static_cast<uint32_t>(f.height) > maxDim) return out;

    try {
        DataWriter writer;
        const uint8_t* begin = f.bgra.data();
        writer.WriteBytes(winrt::array_view<uint8_t const>(begin, begin + f.bgra.size()));
        IBuffer buffer = writer.DetachBuffer();

        SoftwareBitmap bitmap = SoftwareBitmap::CreateCopyFromBuffer(
            buffer, BitmapPixelFormat::Bgra8, f.width, f.height, BitmapAlphaMode::Ignore);

        auto result = engine_.RecognizeAsync(bitmap).get();

        for (auto const& line : result.Lines()) {
            std::vector<::OcrLine> words;
            float prevRight = 0.f, prevH = 0.f;

            // Keep only the game-language parts of each stretch of text.
            auto flush = [&] {
                for (auto& part : SourceParts(words, lang_)) out.push_back(std::move(part));
                words.clear();
            };

            for (auto const& word : line.Words()) {
                const auto b = word.BoundingRect();
                std::wstring t = word.Text().c_str();
                if (t.empty()) continue;

                if (!words.empty() && (b.X - prevRight) > SEGMENT_GAP_FACTOR * std::max(prevH, b.Height)) flush();

                RECT wr{static_cast<LONG>(b.X), static_cast<LONG>(b.Y),
                        static_cast<LONG>(b.X + b.Width), static_cast<LONG>(b.Y + b.Height)};
                words.push_back({t, wr});

                prevRight = b.X + b.Width;
                prevH = b.Height;
            }
            flush();
        }
    } catch (winrt::hresult_error const&) {
        out.clear();
    }
    return out;
}
