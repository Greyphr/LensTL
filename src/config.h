#pragma once
#include <windows.h>

#include <string>

#include "language.h"

struct Hotkey {
    UINT mods = 0;
    UINT vk = 0;
};

// Parses strings like "CTRL+ALT+T", "F8", "SHIFT+F9"; returns `fallback` if invalid.
Hotkey ParseHotkeyString(const std::wstring& text, const Hotkey& fallback);

struct Config {
    std::wstring provider = L"local";
    std::wstring localEndpoint = L"http://127.0.0.1:8765/translate";

    std::wstring deeplKey;
    std::wstring deeplSource = L"ZH";
    std::wstring deeplTarget = L"EN-US";

    int monitorIndex = 0;
    int scanIntervalMs = 80;
    double changeThresholdPct = 0.1;
    int regionX = 0, regionY = 0, regionW = 0, regionH = 0;

    Lang lang = Lang::Zh;
    std::wstring ocrLanguage = L"zh-Hans-CN";
    int minCjkChars = 1;

    std::wstring fontName = L"Segoe UI";
    int minFontPx = 8;
    int maxFontPx = 40;
    int paddingPx = 6;
    bool autoFontSize = true;
    int fontPx = 20;
    int bgOpacityPct = 75;

    // [subtitles] auto-generate English subtitles from audio output (speech recognition).
    bool subtitles = false;

    Hotkey hkToggle{MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'T'};
    Hotkey hkRefresh{MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'R'};
    Hotkey hkQuit{MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'Q'};

    // Switches OCR and translation to a language. For Chinese, config.ini values are kept.
    void UseLanguage(Lang l);
    std::wstring Endpoint() const;
    static std::wstring DefaultPath();
    static Config Load(const std::wstring& path);
};
