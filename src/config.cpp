#include "config.h"

#include <algorithm>
#include <cwctype>
#include <vector>

namespace {

std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

bool EndsWith(const std::wstring& s, const std::wstring& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::wstring GetStr(const wchar_t* path, const wchar_t* section, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[1024];
    GetPrivateProfileStringW(section, key, def, buf, 1024, path);
    return Trim(buf);
}

int GetInt(const wchar_t* path, const wchar_t* section, const wchar_t* key, int def) {
    return GetPrivateProfileIntW(section, key, def, path);
}

}  // namespace

Hotkey ParseHotkeyString(const std::wstring& text, const Hotkey& fallback) {
    std::vector<std::wstring> tokens;
    std::wstring tok;
    for (wchar_t c : text + L"+") {
        if (c == L'+') {
            if (!tok.empty()) tokens.push_back(tok);
            tok.clear();
        } else if (!iswspace(c)) {
            tok += static_cast<wchar_t>(towupper(c));
        }
    }

    Hotkey hk{MOD_NOREPEAT, 0};
    for (const auto& t : tokens) {
        if (t == L"CTRL" || t == L"CONTROL") hk.mods |= MOD_CONTROL;
        else if (t == L"ALT") hk.mods |= MOD_ALT;
        else if (t == L"SHIFT") hk.mods |= MOD_SHIFT;
        else if (t == L"WIN") hk.mods |= MOD_WIN;
        else if (t.size() >= 2 && t[0] == L'F' && std::all_of(t.begin() + 1, t.end(), ::iswdigit)) {
            int n = _wtoi(t.c_str() + 1);
            if (n < 1 || n > 24) return fallback;
            hk.vk = VK_F1 + n - 1;
        } else if (t.size() == 1 && iswalnum(t[0])) {
            hk.vk = t[0];
        } else {
            return fallback;
        }
    }
    return hk.vk ? hk : fallback;
}

void Config::UseLanguage(Lang l) {
    if (l != lang) {
        ocrLanguage = OcrTag(l);
        deeplSource = SourceCode(l);
        lang = l;
    }
}

std::wstring Config::Endpoint() const {
    if (provider == L"deepl") {
        return EndsWith(deeplKey, L":fx") ? L"https://api-free.deepl.com/v2/translate"
                                          : L"https://api.deepl.com/v2/translate";
    }
    return localEndpoint;
}

std::wstring Config::DefaultPath() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    size_t slash = p.find_last_of(L"\\/");
    p = (slash == std::wstring::npos) ? L"" : p.substr(0, slash + 1);
    return p + L"config.ini";
}

Config Config::Load(const std::wstring& path) {
    Config c;
    const wchar_t* p = path.c_str();

    c.provider = GetStr(p, L"translator", L"provider", c.provider.c_str());
    std::transform(c.provider.begin(), c.provider.end(), c.provider.begin(),
                   [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
    c.localEndpoint = GetStr(p, L"local", L"endpoint", c.localEndpoint.c_str());

    c.deeplKey = GetStr(p, L"deepl", L"api_key", L"");
    if (c.deeplKey.empty()) {
        wchar_t env[256];
        DWORD n = GetEnvironmentVariableW(L"DEEPL_API_KEY", env, 256);
        if (n > 0 && n < 256) c.deeplKey = Trim(env);
    }
    c.deeplSource = GetStr(p, L"deepl", L"source_lang", c.deeplSource.c_str());
    c.deeplTarget = GetStr(p, L"deepl", L"target_lang", c.deeplTarget.c_str());

    c.monitorIndex = GetInt(p, L"capture", L"monitor", c.monitorIndex);
    c.scanIntervalMs = std::clamp(GetInt(p, L"capture", L"scan_interval_ms", c.scanIntervalMs), 50, 2000);
    c.changeThresholdPct = _wtof(GetStr(p, L"capture", L"change_threshold_pct", L"0.1").c_str());
    c.regionX = GetInt(p, L"capture", L"region_x", 0);
    c.regionY = GetInt(p, L"capture", L"region_y", 0);
    c.regionW = GetInt(p, L"capture", L"region_w", 0);
    c.regionH = GetInt(p, L"capture", L"region_h", 0);

    c.ocrLanguage = GetStr(p, L"ocr", L"language", c.ocrLanguage.c_str());
    c.minCjkChars = std::max(1, GetInt(p, L"ocr", L"min_cjk_chars", c.minCjkChars));

    c.UseLanguage(ParseLang(GetStr(p, L"ocr", L"source", L"zh")));

    c.fontName = GetStr(p, L"overlay", L"font", c.fontName.c_str());
    c.minFontPx = std::clamp(GetInt(p, L"overlay", L"min_font_px", c.minFontPx), 6, 72);
    c.maxFontPx = std::clamp(GetInt(p, L"overlay", L"max_font_px", c.maxFontPx), c.minFontPx, 96);
    c.paddingPx = std::max(0, GetInt(p, L"overlay", L"padding_px", c.paddingPx));
    c.autoFontSize = GetInt(p, L"overlay", L"auto_font_size", c.autoFontSize ? 1 : 0) != 0;
    c.fontPx = std::clamp(GetInt(p, L"overlay", L"font_px", c.fontPx), 6, 96);
    c.bgOpacityPct = std::clamp(GetInt(p, L"overlay", L"bg_opacity", c.bgOpacityPct), 0, 100);

    c.subtitles = GetInt(p, L"subtitles", L"enabled", c.subtitles ? 1 : 0) != 0;

    c.hkToggle = ParseHotkeyString(GetStr(p, L"hotkeys", L"toggle", L"CTRL+ALT+T"), c.hkToggle);
    c.hkRefresh = ParseHotkeyString(GetStr(p, L"hotkeys", L"refresh", L"CTRL+ALT+R"), c.hkRefresh);
    c.hkQuit = ParseHotkeyString(GetStr(p, L"hotkeys", L"quit", L"CTRL+ALT+Q"), c.hkQuit);
    return c;
}
