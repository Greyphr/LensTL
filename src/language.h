#pragma once
#include <cwctype>
#include <string>

// Game languages LensTL can translate into English.
enum class Lang { Zh, Ja, De, Ru };

inline Lang ParseLang(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    if (s == L"ja") return Lang::Ja;
    if (s == L"de") return Lang::De;
    if (s == L"ru") return Lang::Ru;
    return Lang::Zh;
}

// Windows OCR language tag.
inline const wchar_t* OcrTag(Lang l) {
    return l == Lang::Ja ? L"ja-JP" : l == Lang::De ? L"de-DE" : l == Lang::Ru ? L"ru-RU" : L"zh-Hans-CN";
}

// Source language code sent to DeepL and the offline helper.
inline const wchar_t* SourceCode(Lang l) {
    return l == Lang::Ja ? L"JA" : l == Lang::De ? L"DE" : l == Lang::Ru ? L"RU" : L"ZH";
}

// German and Russian put spaces between words; Chinese and Japanese don't.
inline bool UsesSpaces(Lang l) { return l == Lang::De || l == Lang::Ru; }
