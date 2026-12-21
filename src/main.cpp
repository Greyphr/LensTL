#include <windows.h>
#include <shellapi.h>
#include <unknwn.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <winrt/Windows.Foundation.h>

#include "config.h"
#include "ocr.h"
#include "overlay.h"
#include "pipeline.h"
#include "translator.h"

#define IDI_APPICON 101

namespace {

constexpr int HOTKEY_TOGGLE = 1;
constexpr int HOTKEY_REFRESH = 2;
constexpr int HOTKEY_QUIT = 3;

struct MonitorInfoEntry {
    bool primary;
    RECT rect;
};

BOOL CALLBACK MonitorEnumProc(HMONITOR mon, HDC, LPRECT, LPARAM lp) {
    auto* list = reinterpret_cast<std::vector<MonitorInfoEntry>*>(lp);
    MONITORINFO mi{sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi)) {
        list->push_back({(mi.dwFlags & MONITORINFOF_PRIMARY) != 0, mi.rcMonitor});
    }
    return TRUE;
}

bool GetMonitorRect(int index, RECT& out) {
    std::vector<MonitorInfoEntry> mons;
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&mons));
    if (mons.empty()) return false;
    std::stable_partition(mons.begin(), mons.end(), [](const MonitorInfoEntry& m) { return m.primary; });
    if (index < 0 || index >= (int)mons.size()) return false;
    out = mons[index].rect;
    return true;
}

void Fail(const std::wstring& msg) {
    MessageBoxW(nullptr, msg.c_str(), L"LensTL", MB_OK | MB_ICONERROR);
}

struct LaunchArgs {
    HWND target = nullptr;
    int autoFont = -1;
    int fontPx = -1;
    int bgOpacity = -1;
    int scanMs = -1;
    int subtitles = -1;
    std::wstring source;
    std::wstring hkToggle;
    std::wstring hkRefresh;
    std::wstring hkQuit;
};

bool ParseIntArg(const std::wstring& arg, const std::wstring& prefix, int& out) {
    if (arg.rfind(prefix, 0) != 0) return false;
    const wchar_t* s = arg.c_str() + prefix.size();
    wchar_t* end = nullptr;
    long v = wcstol(s, &end, 10);
    if (end == s) return false;
    out = static_cast<int>(v);
    return true;
}

LaunchArgs ParseLaunchArgs() {
    LaunchArgs out;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return out;

    const std::wstring targetPrefix = L"--target-hwnd=";
    for (int i = 1; i < argc; ++i) {
        const std::wstring& a = argv[i];
        if (a.rfind(targetPrefix, 0) == 0) {
            wchar_t* end = nullptr;
            unsigned long long v = wcstoull(a.c_str() + targetPrefix.size(), &end, 10);
            if (end != a.c_str() + targetPrefix.size() && v != 0) {
                out.target = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(v));
            }
        } else if (a.rfind(L"--source=", 0) == 0) {
            out.source = a.substr(9);
        } else if (a.rfind(L"--hk-toggle=", 0) == 0) {
            out.hkToggle = a.substr(12);
        } else if (a.rfind(L"--hk-refresh=", 0) == 0) {
            out.hkRefresh = a.substr(13);
        } else if (a.rfind(L"--hk-quit=", 0) == 0) {
            out.hkQuit = a.substr(10);
        } else {
            int v = 0;
            if (ParseIntArg(a, L"--auto-font=", v)) out.autoFont = v;
            else if (ParseIntArg(a, L"--font-px=", v)) out.fontPx = v;
            else if (ParseIntArg(a, L"--bg-opacity=", v)) out.bgOpacity = v;
            else if (ParseIntArg(a, L"--scan-ms=", v)) out.scanMs = v;
            else if (ParseIntArg(a, L"--subtitles=", v)) out.subtitles = v;
        }
    }
    LocalFree(argv);
    return out;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    // Real pixel coordinates on high-DPI displays (must be first).
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::multi_threaded);

    const std::wstring configPath = Config::DefaultPath();
    Config cfg = Config::Load(configPath);
    const LaunchArgs args = ParseLaunchArgs();
    if (!args.source.empty()) cfg.UseLanguage(ParseLang(args.source));
    if (args.autoFont >= 0) cfg.autoFontSize = args.autoFont != 0;
    if (args.fontPx > 0) cfg.fontPx = std::clamp(args.fontPx, 6, 96);
    if (args.bgOpacity >= 0) cfg.bgOpacityPct = std::clamp(args.bgOpacity, 0, 100);
    if (args.scanMs > 0) cfg.scanIntervalMs = std::clamp(args.scanMs, 50, 2000);
    if (args.subtitles >= 0) cfg.subtitles = args.subtitles != 0;
    if (!args.hkToggle.empty()) cfg.hkToggle = ParseHotkeyString(args.hkToggle, cfg.hkToggle);
    if (!args.hkRefresh.empty()) cfg.hkRefresh = ParseHotkeyString(args.hkRefresh, cfg.hkRefresh);
    if (!args.hkQuit.empty()) cfg.hkQuit = ParseHotkeyString(args.hkQuit, cfg.hkQuit);

    const bool useDeepL = (cfg.provider == L"deepl");
    if (!useDeepL && cfg.provider != L"local") {
        Fail(L"Unknown [translator] provider '" + cfg.provider + L"'. Use 'local' or 'deepl'.");
        return 1;
    }
    if (useDeepL && cfg.deeplKey.empty()) {
        Fail(L"No DeepL API key found.\n\nPut it in config.ini ([deepl] api_key) next to the exe, "
             L"or set the DEEPL_API_KEY environment variable.\n\nExpected config at:\n" + configPath);
        return 1;
    }

    RECT monitor{};
    if (!GetMonitorRect(cfg.monitorIndex, monitor)) {
        Fail(L"Monitor index " + std::to_wstring(cfg.monitorIndex) + L" does not exist.");
        return 1;
    }

    // Optional: follow one selected application window instead of the whole monitor.
    HWND targetWindow = args.target;
    if (targetWindow && !IsWindow(targetWindow)) {
        Fail(L"The selected application window is no longer open.\n\n"
             L"Pick it again in LensTL Launcher (Refresh, then select the app).");
        return 1;
    }

    OcrReader ocr;
    std::wstring err;
    if (!ocr.Init(cfg.ocrLanguage, cfg.lang, err)) {
        Fail(err);
        return 1;
    }

    Translator translator(cfg.Endpoint(), useDeepL ? cfg.deeplKey : std::wstring(),
                          cfg.deeplSource, cfg.deeplTarget, cfg.localEndpoint);

    HICON appIcon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));

    Overlay overlay;
    if (!overlay.Create(inst, monitor, cfg, appIcon)) {
        Fail(L"Could not create the overlay window.");
        return 1;
    }
    if (!overlay.ExcludedFromCapture()) {
        Fail(L"LensTL could not isolate the overlay from screen capture on this Windows version, "
             L"so it would read its own English text back. Exiting.");
        return 1;
    }

    Pipeline pipeline(cfg, monitor, overlay, ocr, translator, targetWindow);

    std::wstring hotkeyProblems;
    auto reg = [&](int id, const Hotkey& hk, const wchar_t* name) {
        if (!RegisterHotKey(nullptr, id, hk.mods, hk.vk)) {
            hotkeyProblems += L"  - " + std::wstring(name) + L"\n";
        }
    };
    reg(HOTKEY_TOGGLE, cfg.hkToggle, L"toggle");
    reg(HOTKEY_REFRESH, cfg.hkRefresh, L"refresh");
    reg(HOTKEY_QUIT, cfg.hkQuit, L"quit");
    if (!hotkeyProblems.empty()) {
        MessageBoxW(nullptr,
                    (L"These hotkeys could not be registered (already used by another app?):\n" +
                     hotkeyProblems + L"\nChange them in config.ini [hotkeys].").c_str(),
                    L"LensTL", MB_OK | MB_ICONWARNING);
    }

    pipeline.Start();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_HOTKEY) {
            switch (msg.wParam) {
                case HOTKEY_TOGGLE:  pipeline.ToggleEnabled(); break;
                case HOTKEY_REFRESH: pipeline.ForceRefresh();  break;
                case HOTKEY_QUIT:    PostQuitMessage(0);       break;
                default: break;
            }
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    pipeline.Stop();
    UnregisterHotKey(nullptr, HOTKEY_TOGGLE);
    UnregisterHotKey(nullptr, HOTKEY_REFRESH);
    UnregisterHotKey(nullptr, HOTKEY_QUIT);
    return 0;
}
