#pragma once
#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

#include "frame_utils.h"
#include "language.h"

// Cuts an OCR line down to the game's language, so English is not sent to the translator or covered.
// German uses the same letters as English, so it can't be separated here (see SameText).

// Longest run of English (in letters) that may stay inside a sentence, e.g. "打开 Steam 客户端".
constexpr int MAX_EMBEDDED_LETTERS = 12;

inline int CountLatin(const std::wstring& s) {
    int n = 0;
    for (wchar_t c : s) n += (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
    return n;
}

inline bool IsKana(wchar_t c) { return (c >= 0x3041 && c <= 0x30FF && c != 0x30FB) || (c >= 0xFF66 && c <= 0xFF9F); }
inline bool IsCyrillic(wchar_t c) { return c >= 0x0400 && c <= 0x04FF; }
inline bool IsGermanLetter(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= 0x00C0 && c <= 0x00FF && c != 0x00D7 && c != 0x00F7);
}

// How many characters belong to the game's language.
inline int CountSource(const std::wstring& s, Lang lang) {
    int n = 0;
    for (wchar_t c : s) {
        switch (lang) {
            case Lang::Zh: n += IsCjk(c); break;
            case Lang::Ja: n += IsCjk(c) || IsKana(c) || c == 0x3005; break;
            case Lang::Ru: n += IsCyrillic(c); break;
            case Lang::De: n += IsGermanLetter(c); break;
        }
    }
    return n;
}

// Simple shapes that OCR often "sees" in English letters, lines and icons.
inline bool OnlyLookalikes(const std::wstring& s, Lang lang) {
    static const std::wstring lookalikes = L"一丨丿丶亅乚口ー";
    for (wchar_t c : s) {
        if (CountSource(std::wstring(1, c), lang) && lookalikes.find(c) == std::wstring::npos) return false;
    }
    return true;
}

inline void AppendWord(OcrLine& line, const OcrLine& w, bool spaced) {
    if (line.text.empty()) {
        line = w;
        return;
    }
    auto isAlnum = [](wchar_t c) { return c < 128 && iswalnum(c); };
    if (spaced) {
        // No space before closing punctuation ("Hallo !" -> "Hallo!"), space before words after it.
        const wchar_t f = w.text.front();
        const bool attach = f == L',' || f == L'.' || f == L';' || f == L':' || f == L'!' || f == L'?' ||
                            f == L')' || f == L']' || f == L'}' || f == L'…' || f == 0x00BB || f == 0x201D;
        if (!attach) line.text += L' ';
    } else if (isAlnum(line.text.back()) && isAlnum(w.text.front())) {
        line.text += L' ';
    }
    line.text += w.text;
    line.rect.left = std::min(line.rect.left, w.rect.left);
    line.rect.top = std::min(line.rect.top, w.rect.top);
    line.rect.right = std::max(line.rect.right, w.rect.right);
    line.rect.bottom = std::max(line.rect.bottom, w.rect.bottom);
}

inline std::vector<OcrLine> SourceParts(const std::vector<OcrLine>& words, Lang lang) {
    const bool spaced = UsesSpaces(lang);
    std::vector<OcrLine> out;
    OcrLine cur;                    // game text collected so far
    std::vector<OcrLine> pending;   // words after it that may or may not belong to it
    int pendingLetters = 0;

    // German: keep the whole line. Russian OCR can mix look-alike Latin letters into a word,
    // so a word counts as Russian only if it is mostly Cyrillic.
    auto isSource = [&](const std::wstring& t) {
        const int n = CountSource(t, lang);
        return n > 0 && (lang != Lang::Ru || n > CountLatin(t));
    };
    auto flush = [&] {
        // Keep trailing numbers/punctuation ("金币 100"), but nothing from the first English word on.
        for (const auto& p : pending) {
            if (cur.text.empty() || CountLatin(p.text) > 0) break;
            AppendWord(cur, p, spaced);
        }
        const bool tooShort = spaced && CountSource(cur.text, lang) < 2;  // a stray letter
        if (!cur.text.empty() && !tooShort && !OnlyLookalikes(cur.text, lang)) out.push_back(cur);
        cur = OcrLine{};
        pending.clear();
        pendingLetters = 0;
    };

    for (const auto& w : words) {
        if (isSource(w.text)) {
            if (pendingLetters > MAX_EMBEDDED_LETTERS) flush();
            for (const auto& p : pending) {
                if (cur.text.empty() && CountLatin(p.text) > 0) continue;
                AppendWord(cur, p, spaced);
            }
            pending.clear();
            pendingLetters = 0;
            AppendWord(cur, w, spaced);
        } else if (cur.text.empty() && CountLatin(w.text) > 0) {
            pending.clear();  // leading English: drop it, and anything before it
        } else {
            pending.push_back(w);
            pendingLetters += CountLatin(w.text);
        }
    }
    flush();
    return out;
}

// True when the "translation" is the text itself, e.g. English while German is selected.
inline bool SameText(const std::wstring& a, const std::wstring& b) {
    auto plain = [](const std::wstring& s) {
        std::wstring r;
        for (wchar_t c : s) {
            // Keep non-ASCII letters too (German umlauts, Russian Cyrillic); C-locale iswalnum only knows ASCII.
            const bool letter = iswalnum(c) || (c >= 0x00C0 && c <= 0x024F) || (c >= 0x0400 && c <= 0x04FF);
            if (letter) r += static_cast<wchar_t>(towlower(c));
        }
        return r;
    };
    return plain(a) == plain(b);
}
