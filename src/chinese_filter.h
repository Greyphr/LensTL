#pragma once
#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

#include "frame_utils.h"

// Cuts an OCR line down to its Chinese parts, so English is never sent to the translator
// or covered by the overlay.

// Longest run of English (in letters) that may stay inside a Chinese sentence, e.g. "打开 Steam 客户端".
constexpr int MAX_EMBEDDED_LETTERS = 12;

inline int CountLatin(const std::wstring& s) {
    int n = 0;
    for (wchar_t c : s) n += (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
    return n;
}

// Simple shapes that OCR often "sees" in English letters, lines and icons.
inline bool OnlyLookalikes(const std::wstring& s) {
    static const std::wstring lookalikes = L"一丨丿丶亅乚口";
    for (wchar_t c : s) {
        if (IsCjk(c) && lookalikes.find(c) == std::wstring::npos) return false;
    }
    return true;
}

inline std::vector<OcrLine> ChineseParts(const std::vector<OcrLine>& words) {
    std::vector<OcrLine> out;
    OcrLine cur;                    // Chinese text collected so far
    std::vector<OcrLine> pending;   // words after it that may or may not belong to it
    int pendingLetters = 0;

    auto append = [](OcrLine& line, const OcrLine& w) {
        if (line.text.empty()) {
            line = w;
            return;
        }
        auto isAlnum = [](wchar_t c) { return c < 128 && iswalnum(c); };
        if (isAlnum(line.text.back()) && isAlnum(w.text.front())) line.text += L' ';
        line.text += w.text;
        line.rect.left = std::min(line.rect.left, w.rect.left);
        line.rect.top = std::min(line.rect.top, w.rect.top);
        line.rect.right = std::max(line.rect.right, w.rect.right);
        line.rect.bottom = std::max(line.rect.bottom, w.rect.bottom);
    };
    auto flush = [&] {
        // Keep trailing numbers/punctuation ("金币 100"), but nothing from the first English word on.
        for (const auto& p : pending) {
            if (cur.text.empty() || CountLatin(p.text) > 0) break;
            append(cur, p);
        }
        if (!cur.text.empty() && !OnlyLookalikes(cur.text)) out.push_back(cur);
        cur = OcrLine{};
        pending.clear();
        pendingLetters = 0;
    };

    for (const auto& w : words) {
        if (CountCjk(w.text) > 0) {
            if (pendingLetters > MAX_EMBEDDED_LETTERS) flush();
            // Before the first Chinese word, keep only the numbers/symbols that follow any English.
            for (const auto& p : pending) {
                if (cur.text.empty() && CountLatin(p.text) > 0) continue;
                append(cur, p);
            }
            pending.clear();
            pendingLetters = 0;
            append(cur, w);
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
