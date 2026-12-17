#include <windows.h>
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

constexpr int kHotkeyToggle = 1;
constexpr int kHotkeyRefresh = 2;
constexpr int kHotkeyQuit = 3;

struct MonitorInfoEntry {
    bool primary;
    RECT rect;
};

BOOL CALLBACK MonitorEnumProc(HMONITOR mon, HDC, LPRECT, LPARAM lp) {
    auto* list = reinterpret_cast<std::vector<MonitorInfoEntry>*>(lp);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(mon, &mi)) {
        list->push_back({(mi.dwFlags & MONITORINFOF_PRIMARY) != 0, mi.rcMonitor});
    }
    return TRUE;
}

// Index 0 = primary monitor, then the others in enumeration order.
bool GetMonitorRect(int index, RECT& out) {
    std::vector<MonitorInfoEntry> mons;
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&mons));
    if (mons.empty()) return false;
    std::stable_partition(mons.begin(), mons.end(), [](const MonitorInfoEntry& m) { return m.primary; });
    if (index < 0 || index >= static_cast<int>(mons.size())) return false;
    out = mons[static_cast<size_t>(index)].rect;
    return true;
}

void Fail(const std::wstring& msg) {
    MessageBoxW(nullptr, msg.c_str(), L"LensTL", MB_OK | MB_ICONERROR);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    // Real pixel coordinates on high-DPI displays (must be first).
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::multi_threaded);

    const std::wstring configPath = Config::DefaultPath();
    Config cfg = Config::Load(configPath);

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

    OcrReader ocr;
    std::wstring err;
    if (!ocr.Init(cfg.ocrLanguage, err)) {
        Fail(err);
        return 1;
    }

    Translator translator(cfg.Endpoint(), useDeepL ? cfg.deeplKey : std::wstring(),
                          cfg.deeplSource, cfg.deeplTarget);

    HICON appIcon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));

    Overlay overlay;
    if (!overlay.Create(inst, monitor, cfg, appIcon)) {
        Fail(L"Could not create the overlay window.");
        return 1;
    }
    if (!overlay.ExcludedFromCapture()) {
        Fail(L"This version of Windows cannot hide the overlay from screen capture "
             L"(needs Windows 10 version 2004 / build 19041 or newer).\n\n"
             L"Without it the app would read its own English text back. Exiting.");
        return 1;
    }

    Pipeline pipeline(cfg, monitor, overlay, ocr, translator);

    std::wstring hotkeyProblems;
    auto reg = [&](int id, const Hotkey& hk, const wchar_t* name) {
        if (!RegisterHotKey(nullptr, id, hk.mods, hk.vk)) {
            hotkeyProblems += std::wstring(L"  - ") + name + L"\n";
        }
    };
    reg(kHotkeyToggle, cfg.hkToggle, L"toggle");
    reg(kHotkeyRefresh, cfg.hkRefresh, L"refresh");
    reg(kHotkeyQuit, cfg.hkQuit, L"quit");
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
                case kHotkeyToggle:  pipeline.ToggleEnabled(); break;
                case kHotkeyRefresh: pipeline.ForceRefresh();  break;
                case kHotkeyQuit:    PostQuitMessage(0);       break;
                default: break;
            }
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    pipeline.Stop();
    UnregisterHotKey(nullptr, kHotkeyToggle);
    UnregisterHotKey(nullptr, kHotkeyRefresh);
    UnregisterHotKey(nullptr, kHotkeyQuit);
    return 0;
}
