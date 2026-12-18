#pragma once
#include <windows.h>

#include <string>

struct Hotkey {
    UINT mods = 0;
    UINT vk = 0;
};

struct Config {
    // [translator]
    std::wstring provider = L"local";  // "local" (offline helper) or "deepl"

    // [local]
    std::wstring localEndpoint = L"http://127.0.0.1:8765/translate";

    // [deepl]
    std::wstring deeplKey;
    std::wstring deeplSource = L"ZH";
    std::wstring deeplTarget = L"EN-US";

    // [capture]
    int monitorIndex = 0;
    int scanIntervalMs = 300;
    double changeThresholdPct = 0.1;
    int regionX = 0, regionY = 0, regionW = 0, regionH = 0;

    // [ocr]
    std::wstring ocrLanguage = L"zh-Hans-CN";
    int minCjkChars = 1;

    // [overlay]
    std::wstring fontName = L"Segoe UI";
    int minFontPx = 8;
    int maxFontPx = 40;
    int paddingPx = 6;
    bool autoFontSize = true;   // shrink font to fit the original text box
    int fontPx = 20;            // fixed font size when autoFontSize is false
    int bgOpacityPct = 75;      // black box opacity, 0 = invisible ... 100 = solid black

    // [hotkeys]
    Hotkey hkToggle{MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'T'};
    Hotkey hkRefresh{MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'R'};
    Hotkey hkQuit{MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'Q'};

    // URL the translator should POST to for the chosen provider.
    std::wstring Endpoint() const;

    static std::wstring DefaultPath();  // config.ini next to the exe
    static Config Load(const std::wstring& path);
};
