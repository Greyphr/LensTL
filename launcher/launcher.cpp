// LensTL Launcher - small control window + system tray icon that starts and stops
// the offline translation helper and LensTL.exe, so the app is easy to run in the background.

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <string>
#include <vector>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

#define IDI_APPICON 101

namespace {

constexpr wchar_t kClassName[] = L"LensTL_Launcher_Window";
constexpr wchar_t kWindowTitle[] = L"LensTL Launcher";

constexpr int kCmdShow = 4001;
constexpr int kCmdStart = 4002;
constexpr int kCmdStop = 4003;
constexpr int kCmdExit = 4004;
constexpr int kCmdSetup = 4005;

constexpr int kIdTargetCombo = 4010;
constexpr int kIdRefresh = 4011;
constexpr int kIdAutoFont = 4020;
constexpr int kIdFontSlider = 4021;
constexpr int kIdOpacitySlider = 4022;
constexpr int kIdHkStart = 4030;
constexpr int kIdHkStop = 4031;
constexpr int kIdHkToggle = 4032;
constexpr int kIdHkRefresh = 4033;
constexpr int kIdHkQuit = 4034;
constexpr int kIdTabMain = 4041;
constexpr int kIdTabHotkeys = 4042;
constexpr int kIdLangCombo = 4050;
constexpr int kIdSubs = 4051;

constexpr UINT kHotkeyStartId = 0x4C01;
constexpr UINT kHotkeyStopId = 0x4C02;

// Dark theme colors.
constexpr COLORREF kColBg = RGB(30, 31, 34);
constexpr COLORREF kColAlt = RGB(43, 45, 49);
constexpr COLORREF kColText = RGB(230, 230, 230);
constexpr COLORREF kColMuted = RGB(160, 163, 170);
constexpr COLORREF kColDisabled = RGB(115, 118, 124);
constexpr COLORREF kColBorder = RGB(70, 72, 78);
constexpr COLORREF kColBtn = RGB(47, 50, 56);
constexpr COLORREF kColBtnPressed = RGB(62, 66, 74);
constexpr COLORREF kColAccent = RGB(79, 140, 255);
HBRUSH g_bgBrush = nullptr;
HBRUSH g_altBrush = nullptr;

constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kTrayIconId = 1;
constexpr UINT_PTR kTimerStart = 1;
constexpr UINT_PTR kTimerPoll = 2;

// Give the Python helper a few seconds to load the model before starting LensTL.
constexpr UINT kHelperStartDelayMs = 5000;
constexpr UINT kPollIntervalMs = 500;

enum class State { Stopped, Starting, Running, Installing };

HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
HWND g_title = nullptr;
HWND g_status = nullptr;
HWND g_btnStart = nullptr;
HWND g_btnStop = nullptr;
HWND g_btnSetup = nullptr;
HWND g_combo = nullptr;
HWND g_btnRefresh = nullptr;
HWND g_chkAuto = nullptr;
HWND g_sliderFont = nullptr;
HWND g_sliderOpacity = nullptr;
HWND g_lblFont = nullptr;
HWND g_lblOpacity = nullptr;
HWND g_hint = nullptr;
HWND g_langCombo = nullptr;
HWND g_chkSubs = nullptr;
bool g_subtitles = false;

struct Language {
    const wchar_t* code;
    const wchar_t* name;
    const wchar_t* ocrDirs[2];  // folder names under Windows\\OCR
    const wchar_t* modelSuffix;
};
const Language kLanguages[] = {
    {L"zh", L"Chinese", {L"zh-cn", L"zh-hans-cn"}, L""},
    {L"ja", L"Japanese", {L"ja", L"ja-jp"}, L"-ja"},
    {L"de", L"German", {L"de-de", L"de"}, L"-de"},
    {L"ru", L"Russian", {L"ru", L"ru-ru"}, L"-ru"},
};
int g_lang = 0;
HWND g_tabMain = nullptr;
HWND g_tabHotkeys = nullptr;
WNDPROC g_comboOldProc = nullptr;
WNDPROC g_langComboOldProc = nullptr;
HWND g_hkEdits[5] = {};
WNDPROC g_hkOldProc[5] = {};
HWND g_hkNote = nullptr;
std::vector<HWND> g_mainPage;
std::vector<HWND> g_hotkeyPage;
int g_currentTab = 0;

// Display settings (persisted in launcher.ini next to the exe).
bool g_autoFont = true;
int g_fontPx = 20;
int g_bgOpacity = 75;

// Hotkey settings (text form, e.g. "CTRL+ALT+S"). Start/Stop belong to the launcher; the others are
// passed to LensTL.exe when it is launched.
std::wstring g_hkStart = L"CTRL+ALT+S";
std::wstring g_hkStop = L"CTRL+ALT+X";
std::wstring g_hkToggle = L"CTRL+ALT+T";
std::wstring g_hkRefresh = L"CTRL+ALT+R";
std::wstring g_hkQuit = L"CTRL+ALT+Q";
HFONT g_fontTitle = nullptr;
HFONT g_fontNormal = nullptr;
HFONT g_fontSmall = nullptr;

NOTIFYICONDATAW g_nid{};
bool g_trayAdded = false;

State g_state = State::Stopped;
std::wstring g_statusText;

HANDLE g_helperProc = nullptr;
HANDLE g_helperJob = nullptr;
HANDLE g_lensProc = nullptr;
HANDLE g_lensJob = nullptr;
HANDLE g_setupProc = nullptr;  // elevated installer process while Setup / Repair runs

std::wstring ExeDir() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring s(buf, n);
    size_t pos = s.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : s.substr(0, pos);
}

bool FileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring Join(const std::wstring& a, const std::wstring& b) {
    return a + L"\\" + b;
}

bool HelperPython(std::wstring& out) {
    out = Join(Join(Join(Join(ExeDir(), L"helper"), L".venv"), L"Scripts"), L"python.exe");
    return FileExists(out);
}

// Checks the `home = ...` line of helper\.venv\pyvenv.cfg points to an existing Python install.
bool VenvBaseValid(const std::wstring& venvDir) {
    std::wifstream f((venvDir + L"\\pyvenv.cfg").c_str());
    if (!f) return false;
    std::wstring line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        const size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = line.substr(0, eq);
        while (!key.empty() && iswspace(key.back())) key.pop_back();
        size_t a = 0;
        while (a < key.size() && iswspace(key[a])) ++a;
        key = key.substr(a);
        if (key == L"home") {
            std::wstring val = line.substr(eq + 1);
            size_t b = 0;
            while (b < val.size() && iswspace(val[b])) ++b;
            size_t e = val.size();
            while (e > b && iswspace(val[e - 1])) --e;
            val = val.substr(b, e - b);
            if (val.empty()) return false;
            return FileExists(val + L"\\python.exe");
        }
    }
    return false;
}

struct DepStatus {
    bool appFiles = false;
    bool ocr = false;
    bool vcRuntime = false;
    bool helperEnv = false;
    bool subtitleDeps = true;

    bool AllOk() const { return appFiles && ocr && vcRuntime && helperEnv && subtitleDeps; }

    std::wstring MissingList() const {
        std::wstring s;
        auto add = [&](const wchar_t* item) {
            if (!s.empty()) s += L", ";
            s += item;
        };
        if (!appFiles) add(L"LensTL program files");
        if (!ocr) add((std::wstring(kLanguages[g_lang].name) + L" OCR language").c_str());
        if (!vcRuntime) add(L"VC++ runtime");
        if (!helperEnv) add(L"helper (Python/model)");
        if (!subtitleDeps) add(L"subtitle packages");
        return s;
    }
};

DepStatus CheckDependencies() {
    DepStatus d;
    const std::wstring dir = ExeDir();
    const std::wstring helper = Join(dir, L"helper");
    const std::wstring venv = Join(helper, L".venv");
    const std::wstring site = Join(Join(venv, L"Lib"), L"site-packages");

    d.appFiles = FileExists(Join(dir, L"LensTL.exe")) && FileExists(Join(helper, L"server.py"));

    wchar_t windir[MAX_PATH] = {};
    GetWindowsDirectoryW(windir, MAX_PATH);
    const std::wstring ocrRoot = std::wstring(windir) + L"\\OCR\\";
    const Language& lang = kLanguages[g_lang];
    d.ocr = DirExists(ocrRoot + lang.ocrDirs[0]) || DirExists(ocrRoot + lang.ocrDirs[1]);

    wchar_t sysdir[MAX_PATH] = {};
    GetSystemDirectoryW(sysdir, MAX_PATH);
    const std::wstring sys = std::wstring(sysdir) + L"\\";
    d.vcRuntime = FileExists(sys + L"vcruntime140.dll") && FileExists(sys + L"vcruntime140_1.dll") &&
                  FileExists(sys + L"msvcp140.dll");

    std::wstring python;
    bool pkgs = HelperPython(python) && VenvBaseValid(venv);
    if (pkgs) {
        for (const wchar_t* m : {L"ctranslate2", L"transformers", L"torch", L"sentencepiece"}) {
            if (!DirExists(Join(site, m)) && !FileExists(Join(site, std::wstring(m) + L".py"))) {
                pkgs = false;
                break;
            }
        }
    }
    d.helperEnv = pkgs && DirExists(Join(helper, std::wstring(L"model") + lang.modelSuffix)) &&
                  DirExists(Join(helper, std::wstring(L"tokenizer") + lang.modelSuffix));
    if (g_subtitles) {
        d.subtitleDeps = DirExists(Join(site, L"faster_whisper")) && DirExists(Join(site, L"soundcard"));
    }
    return d;
}

bool SetupReady(std::wstring* reason = nullptr) {
    const DepStatus d = CheckDependencies();
    if (d.AllOk()) return true;
    if (reason) *reason = L"Missing: " + d.MissingList() + L". Click Setup / Repair to install.";
    return false;
}

std::wstring ProcessExeName(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"";
    wchar_t buf[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    std::wstring name;
    if (QueryFullProcessImageNameW(h, 0, buf, &size)) {
        std::wstring full(buf, size);
        const size_t pos = full.find_last_of(L"\\/");
        name = (pos == std::wstring::npos) ? full : full.substr(pos + 1);
    }
    CloseHandle(h);
    return name;
}

struct WindowEntry {
    HWND hwnd;
    std::wstring title;
    std::wstring exe;
};

BOOL CALLBACK EnumAppWindowsProc(HWND hwnd, LPARAM lp) {
    auto* list = reinterpret_cast<std::vector<WindowEntry>*>(lp);
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;
    if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    if (GetWindowTextLengthW(hwnd) <= 0) return TRUE;

    // Skip cloaked UWP/suspended windows and shell desktop/taskbar windows.
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return TRUE;
    wchar_t cls[64] = {};
    GetClassNameW(hwnd, cls, 64);
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0 ||
        wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return TRUE;

    wchar_t title[256] = {};
    GetWindowTextW(hwnd, title, 256);
    std::wstring t = title;
    if (t.size() > 70) t = t.substr(0, 67) + L"...";
    list->push_back({hwnd, t, ProcessExeName(pid)});
    return TRUE;
}

void RefreshTargetList() {
    if (!g_combo) return;

    // Keep the previous selection if that window is still open.
    HWND previous = nullptr;
    const int prevSel = static_cast<int>(SendMessageW(g_combo, CB_GETCURSEL, 0, 0));
    if (prevSel > 0) previous = reinterpret_cast<HWND>(SendMessageW(g_combo, CB_GETITEMDATA, prevSel, 0));

    SendMessageW(g_combo, CB_RESETCONTENT, 0, 0);
    const int fullIdx = static_cast<int>(SendMessageW(
        g_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Full screen (whole monitor)")));
    if (fullIdx >= 0) SendMessageW(g_combo, CB_SETITEMDATA, fullIdx, 0);

    std::vector<WindowEntry> apps;
    EnumWindows(&EnumAppWindowsProc, reinterpret_cast<LPARAM>(&apps));
    std::sort(apps.begin(), apps.end(), [](const WindowEntry& a, const WindowEntry& b) {
        const int c = _wcsicmp(a.exe.c_str(), b.exe.c_str());
        if (c != 0) return c < 0;
        return _wcsicmp(a.title.c_str(), b.title.c_str()) < 0;
    });

    int select = 0;
    for (const auto& app : apps) {
        std::wstring label = app.title;
        if (!app.exe.empty()) label += L"  -  " + app.exe;
        const int idx = static_cast<int>(SendMessageW(g_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str())));
        if (idx >= 0) {
            SendMessageW(g_combo, CB_SETITEMDATA, idx, reinterpret_cast<LPARAM>(app.hwnd));
            if (app.hwnd == previous) select = idx;
        }
    }
    SendMessageW(g_combo, CB_SETCURSEL, select, 0);
    InvalidateRect(g_combo, nullptr, TRUE);
}

// Selected application window (null = full screen). stale=true when the chosen window was closed.
HWND SelectedTarget(bool& stale) {
    stale = false;
    if (!g_combo) return nullptr;
    const int sel = static_cast<int>(SendMessageW(g_combo, CB_GETCURSEL, 0, 0));
    if (sel <= 0) return nullptr;
    HWND target = reinterpret_cast<HWND>(SendMessageW(g_combo, CB_GETITEMDATA, sel, 0));
    if (target && !IsWindow(target)) {
        stale = true;
        return nullptr;
    }
    return target;
}

HANDLE MakeKillOnCloseJob() {
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job) return nullptr;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info));
    return job;
}

// Stops a process together with any children it spawned (Job Object kills the whole tree).
void StopProcess(HANDLE& proc, HANDLE& job) {
    if (job) {
        TerminateJobObject(job, 1);
    } else if (proc) {
        TerminateProcess(proc, 1);
    }
    if (proc) {
        WaitForSingleObject(proc, 3000);
        CloseHandle(proc);
        proc = nullptr;
    }
    if (job) {
        CloseHandle(job);
        job = nullptr;
    }
}

bool ProcessAlive(HANDLE proc) {
    if (!proc) return false;
    DWORD code = 0;
    return GetExitCodeProcess(proc, &code) && code == STILL_ACTIVE;
}

void SetStatus(const std::wstring& text) {
    g_statusText = text;
    if (g_status) SetWindowTextW(g_status, g_statusText.c_str());
}

std::wstring LauncherIniPath() {
    return Join(ExeDir(), L"launcher.ini");
}

struct ParsedHotkey {
    UINT mods = 0;
    UINT vk = 0;
    bool valid = false;
};

std::wstring TrimUpper(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towupper(c));
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

// Parses "CTRL+ALT+S", "F8", "SHIFT+F9" ... (same format as config.ini [hotkeys]).
ParsedHotkey ParseHotkeyStr(const std::wstring& raw) {
    ParsedHotkey out;
    const std::wstring text = TrimUpper(raw);
    if (text.empty()) return out;
    out.mods = MOD_NOREPEAT;
    size_t pos = 0;
    while (pos <= text.size()) {
        const size_t plus = text.find(L'+', pos);
        std::wstring tok = TrimUpper(text.substr(pos, plus == std::wstring::npos ? std::wstring::npos : plus - pos));
        if (tok.empty()) return ParsedHotkey{};
        if (tok == L"CTRL" || tok == L"CONTROL") {
            out.mods |= MOD_CONTROL;
        } else if (tok == L"ALT") {
            out.mods |= MOD_ALT;
        } else if (tok == L"SHIFT") {
            out.mods |= MOD_SHIFT;
        } else if (tok == L"WIN") {
            out.mods |= MOD_WIN;
        } else if (tok.size() >= 2 && tok[0] == L'F') {
            bool digits = true;
            for (size_t k = 1; k < tok.size(); ++k) {
                if (!iswdigit(tok[k])) digits = false;
            }
            const int n = digits ? _wtoi(tok.c_str() + 1) : 0;
            if (n < 1 || n > 24 || out.vk) return ParsedHotkey{};
            out.vk = static_cast<UINT>(VK_F1 + n - 1);
        } else if (tok.size() == 1 && iswalnum(tok[0])) {
            if (out.vk) return ParsedHotkey{};
            out.vk = static_cast<UINT>(tok[0]);
        } else {
            return ParsedHotkey{};
        }
        if (plus == std::wstring::npos) break;
        pos = plus + 1;
    }
    out.valid = out.vk != 0;
    return out;
}

void LoadSettings() {
    const std::wstring ini = LauncherIniPath();
    g_autoFont = GetPrivateProfileIntW(L"display", L"auto_font", 1, ini.c_str()) != 0;
    g_fontPx = std::clamp<int>(GetPrivateProfileIntW(L"display", L"font_px", 20, ini.c_str()), 10, 48);
    g_bgOpacity = std::clamp<int>(GetPrivateProfileIntW(L"display", L"bg_opacity", 75, ini.c_str()), 0, 100);
    g_subtitles = GetPrivateProfileIntW(L"subtitles", L"enabled", 0, ini.c_str()) != 0;

    wchar_t code[8] = {};
    GetPrivateProfileStringW(L"display", L"language", L"zh", code, 8, ini.c_str());
    g_lang = 0;
    for (int i = 0; i < 4; ++i) {
        if (_wcsicmp(code, kLanguages[i].code) == 0) g_lang = i;
    }

    auto loadHk = [&](const wchar_t* key, const wchar_t* def) -> std::wstring {
        wchar_t buf[128] = {};
        GetPrivateProfileStringW(L"hotkeys", key, def, buf, 128, ini.c_str());
        const std::wstring s = TrimUpper(buf);
        return ParseHotkeyStr(s).valid ? s : std::wstring(def);
    };
    g_hkStart = loadHk(L"start", L"CTRL+ALT+S");
    g_hkStop = loadHk(L"stop", L"CTRL+ALT+X");
    g_hkToggle = loadHk(L"toggle", L"CTRL+ALT+T");
    g_hkRefresh = loadHk(L"refresh", L"CTRL+ALT+R");
    g_hkQuit = loadHk(L"quit", L"CTRL+ALT+Q");
}

void SaveSettings() {
    const std::wstring ini = LauncherIniPath();
    WritePrivateProfileStringW(L"display", L"auto_font", g_autoFont ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"display", L"font_px", std::to_wstring(g_fontPx).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"display", L"bg_opacity", std::to_wstring(g_bgOpacity).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"display", L"language", kLanguages[g_lang].code, ini.c_str());
    WritePrivateProfileStringW(L"subtitles", L"enabled", g_subtitles ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"hotkeys", L"start", g_hkStart.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"hotkeys", L"stop", g_hkStop.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"hotkeys", L"toggle", g_hkToggle.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"hotkeys", L"refresh", g_hkRefresh.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"hotkeys", L"quit", g_hkQuit.c_str(), ini.c_str());
}

void UpdateSettingLabels() {
    if (g_lblFont) {
        const std::wstring t = g_autoFont ? L"Auto" : (std::to_wstring(g_fontPx) + L" px");
        SetWindowTextW(g_lblFont, t.c_str());
    }
    if (g_lblOpacity) SetWindowTextW(g_lblOpacity, (std::to_wstring(g_bgOpacity) + L"%").c_str());
}

void SetHotkeyNote(const std::wstring& text) {
    if (g_hkNote) SetWindowTextW(g_hkNote, text.c_str());
}

std::wstring KeyNameFromVk(UINT vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    return L"";
}

// Hotkey edit boxes capture key combinations instead of accepting typed text.
LRESULT CALLBACK HotkeyEditProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    int idx = -1;
    for (int i = 0; i < 5; ++i) {
        if (g_hkEdits[i] == h) {
            idx = i;
            break;
        }
    }
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
        const UINT vk = static_cast<UINT>(wParam);
        if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) return 0;
        if (vk == VK_ESCAPE || vk == VK_BACK || vk == VK_DELETE) {
            SetWindowTextW(h, L"");
            return 0;
        }
        const std::wstring key = KeyNameFromVk(vk);
        if (key.empty()) return 0;
        std::wstring combo;
        if (GetKeyState(VK_CONTROL) & 0x8000) combo += L"CTRL+";
        if (GetKeyState(VK_MENU) & 0x8000) combo += L"ALT+";
        if (GetKeyState(VK_SHIFT) & 0x8000) combo += L"SHIFT+";
        if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) combo += L"WIN+";
        combo += key;
        SetWindowTextW(h, combo.c_str());
        return 0;
    }
    if (msg == WM_CHAR) return 0;
    if (idx >= 0 && g_hkOldProc[idx]) return CallWindowProcW(g_hkOldProc[idx], h, msg, wParam, lParam);
    return DefWindowProcW(h, msg, wParam, lParam);
}

void UnregisterLauncherHotkeys() {
    if (g_hwnd) {
        UnregisterHotKey(g_hwnd, kHotkeyStartId);
        UnregisterHotKey(g_hwnd, kHotkeyStopId);
    }
}

bool RegisterLauncherHotkeys() {
    if (!g_hwnd) return true;
    UnregisterLauncherHotkeys();
    bool ok = true;
    const ParsedHotkey s = ParseHotkeyStr(g_hkStart);
    if (s.valid) {
        const bool r = RegisterHotKey(g_hwnd, kHotkeyStartId, s.mods, s.vk) != FALSE;
        ok = ok && r;
    }
    const ParsedHotkey q = ParseHotkeyStr(g_hkStop);
    if (q.valid) {
        const bool r = RegisterHotKey(g_hwnd, kHotkeyStopId, q.mods, q.vk) != FALSE;
        ok = ok && r;
    }
    return ok;
}

// Reads the hotkey edit boxes, validates them, saves to launcher.ini and re-registers Start/Stop.
bool ApplyHotkeysFromUi() {
    if (!g_hkEdits[0]) return true;
    std::wstring v[5];
    for (int i = 0; i < 5; ++i) {
        wchar_t buf[128] = {};
        GetWindowTextW(g_hkEdits[i], buf, 128);
        v[i] = TrimUpper(buf);
        SetWindowTextW(g_hkEdits[i], v[i].c_str());
        if (!ParseHotkeyStr(v[i]).valid) {
            SetHotkeyNote(L"Invalid hotkey \"" + v[i] + L"\". Example: CTRL+ALT+S or F8.");
            RegisterLauncherHotkeys();  // keep the previous valid hotkeys working
            return false;
        }
    }
    for (int i = 0; i < 5; ++i) {
        for (int j = i + 1; j < 5; ++j) {
            if (v[i] == v[j]) {
                SetHotkeyNote(L"Each action needs a different hotkey (duplicate: " + v[i] + L").");
                RegisterLauncherHotkeys();
                return false;
            }
        }
    }
    g_hkStart = v[0];
    g_hkStop = v[1];
    g_hkToggle = v[2];
    g_hkRefresh = v[3];
    g_hkQuit = v[4];
    SaveSettings();
    if (!RegisterLauncherHotkeys()) {
        SetHotkeyNote(L"Saved, but a Start/Stop hotkey is already used by another app.");
    } else {
        SetHotkeyNote(L"Hotkeys saved. Start/Stop work now; overlay hotkeys apply next Start.");
    }
    return true;
}

void SwitchTab() {
    const bool hot = g_currentTab == 1;
    for (HWND c : g_mainPage) {
        if (c) ShowWindow(c, hot ? SW_HIDE : SW_SHOW);
    }
    for (HWND c : g_hotkeyPage) {
        if (c) ShowWindow(c, hot ? SW_SHOW : SW_HIDE);
    }
    if (g_tabMain) InvalidateRect(g_tabMain, nullptr, TRUE);
    if (g_tabHotkeys) InvalidateRect(g_tabHotkeys, nullptr, TRUE);
}

void RefreshUi() {
    if (!g_hwnd) return;
    const bool stopped = g_state == State::Stopped;
    if (g_status) SetWindowTextW(g_status, g_statusText.c_str());
    if (g_btnStart) EnableWindow(g_btnStart, stopped && SetupReady());
    if (g_btnStop) EnableWindow(g_btnStop, g_state == State::Starting || g_state == State::Running);
    if (g_btnSetup) EnableWindow(g_btnSetup, stopped);
    if (g_combo) EnableWindow(g_combo, stopped);
    if (g_btnRefresh) EnableWindow(g_btnRefresh, stopped);
    if (g_langCombo) EnableWindow(g_langCombo, stopped);
    if (g_chkAuto) EnableWindow(g_chkAuto, stopped);
    if (g_chkSubs) EnableWindow(g_chkSubs, stopped);
    if (g_sliderFont) EnableWindow(g_sliderFont, stopped && !g_autoFont);
    if (g_sliderOpacity) EnableWindow(g_sliderOpacity, stopped);
    for (HWND c : {g_btnStart, g_btnStop, g_btnSetup, g_btnRefresh, g_chkAuto, g_chkSubs, g_combo, g_langCombo,
                   g_sliderFont, g_sliderOpacity}) {
        if (c) InvalidateRect(c, nullptr, TRUE);
    }
}

// Launches the elevated dependency installer (install_lensTl.ps1) next to the launcher.
bool RunInstaller() {
    const std::wstring dir = ExeDir();
    const std::wstring script = Join(dir, L"install_lensTl.ps1");
    if (!FileExists(script)) {
        SetStatus(L"install_lensTl.ps1 was not found next to the launcher.");
        RefreshUi();
        return false;
    }
    const std::wstring params = L"-NoProfile -ExecutionPolicy Bypass -File \"" + script + L"\"";
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = g_hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = params.c_str();
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) {
        SetStatus(L"Setup was cancelled or could not be started.");
        RefreshUi();
        return false;
    }
    g_setupProc = sei.hProcess;
    g_state = State::Installing;
    SetStatus(L"Installing requirements... follow the installer window.");
    RefreshUi();
    SetTimer(g_hwnd, kTimerPoll, kPollIntervalMs, nullptr);
    return true;
}

void DoSetup() {
    if (g_state != State::Stopped) return;
    SaveSettings();
    RunInstaller();
}

void StopAll() {
    KillTimer(g_hwnd, kTimerStart);
    KillTimer(g_hwnd, kTimerPoll);
    StopProcess(g_lensProc, g_lensJob);
    StopProcess(g_helperProc, g_helperJob);
    g_state = State::Stopped;
}

void DoStop() {
    StopAll();
    std::wstring reason;
    if (!SetupReady(&reason)) {
        SetStatus(reason);
    } else {
        SetStatus(L"Stopped. Click Start to launch LensTL.");
    }
    RefreshUi();
}

void DoLaunchLensTL() {
    KillTimer(g_hwnd, kTimerStart);
    if (g_state != State::Starting) return;

    if (!ProcessAlive(g_helperProc)) {
        StopAll();
        SetStatus(L"The translation helper exited during startup. Is port 8765 already in use?");
        RefreshUi();
        return;
    }

    bool stale = false;
    HWND target = SelectedTarget(stale);
    if (stale) {
        StopAll();
        SetStatus(L"The selected window was closed. Click Refresh and pick another app.");
        RefreshUi();
        return;
    }

    const std::wstring dir = ExeDir();
    const std::wstring exe = Join(dir, L"LensTL.exe");
    std::wstring cmd = L"\"" + exe + L"\"";
    if (target) {
        cmd += L" --target-hwnd=";
        cmd += std::to_wstring(reinterpret_cast<unsigned long long>(target));
    }
    cmd += L" --auto-font=" + std::wstring(g_autoFont ? L"1" : L"0");
    cmd += L" --font-px=" + std::to_wstring(g_fontPx);
    cmd += L" --bg-opacity=" + std::to_wstring(g_bgOpacity);
    cmd += L" --scan-ms=80";
    cmd += L" --subtitles=" + std::wstring(g_subtitles ? L"1" : L"0");
    cmd += L" --source=" + std::wstring(kLanguages[g_lang].code);
    cmd += L" --hk-toggle=" + g_hkToggle;
    cmd += L" --hk-refresh=" + g_hkRefresh;
    cmd += L" --hk-quit=" + g_hkQuit;
    SaveSettings();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    HANDLE job = MakeKillOnCloseJob();
    BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi);
    if (!ok) {
        if (job) CloseHandle(job);
        StopAll();
        SetStatus(L"Could not start LensTL.exe.");
        RefreshUi();
        return;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    CloseHandle(pi.hThread);
    g_lensProc = pi.hProcess;
    g_lensJob = job;
    g_state = State::Running;
    if (target) {
        SetStatus(L"Running - LensTL is showing over the selected app window.");
    } else {
        SetStatus(L"Running - LensTL overlay is active on the whole screen.");
    }
    RefreshUi();
    SetTimer(g_hwnd, kTimerPoll, kPollIntervalMs, nullptr);
}

void DoStart() {
    if (g_state != State::Stopped) return;
    std::wstring reason;
    if (!SetupReady(&reason)) {
        SetStatus(reason);
        RefreshUi();
        return;
    }
    bool stale = false;
    SelectedTarget(stale);
    if (stale) {
        SetStatus(L"The selected window is no longer open. Click Refresh and pick another app.");
        RefreshUi();
        return;
    }

    const std::wstring dir = ExeDir();
    const std::wstring helperDir = Join(dir, L"helper");
    const std::wstring python = Join(Join(helperDir, L".venv"), L"Scripts\\python.exe");
    const std::wstring server = Join(helperDir, L"server.py");
    std::wstring cmd = L"\"" + python + L"\" \"" + server + L"\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    HANDLE job = MakeKillOnCloseJob();
    // CREATE_NO_WINDOW: the helper runs silently in the background (no console window).
    BOOL ok = CreateProcessW(python.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                             helperDir.c_str(), &si, &pi);
    if (!ok) {
        if (job) CloseHandle(job);
        SetStatus(L"Could not start the translation helper.");
        RefreshUi();
        return;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    CloseHandle(pi.hThread);
    g_helperProc = pi.hProcess;
    g_helperJob = job;

    g_state = State::Starting;
    SetStatus(L"Starting translation helper...");
    RefreshUi();
    SetTimer(g_hwnd, kTimerStart, kHelperStartDelayMs, nullptr);
}

void PollProcesses() {
    if (g_state == State::Installing) {
        if (g_setupProc && WaitForSingleObject(g_setupProc, 0) == WAIT_OBJECT_0) {
            DWORD code = 0;
            GetExitCodeProcess(g_setupProc, &code);
            CloseHandle(g_setupProc);
            g_setupProc = nullptr;
            KillTimer(g_hwnd, kTimerPoll);
            g_state = State::Stopped;
            const DepStatus d = CheckDependencies();
            if (d.AllOk()) {
                SetStatus(L"Setup complete. Click Start to launch LensTL.");
            } else {
                SetStatus(L"Missing: " + d.MissingList() + L". See install_log.txt for details.");
            }
            RefreshUi();
        }
        return;
    }
    if (g_state != State::Running) return;

    if (g_lensProc && !ProcessAlive(g_lensProc)) {
        DWORD code = 0;
        GetExitCodeProcess(g_lensProc, &code);
        StopAll();
        if (code == 0) {
            SetStatus(L"LensTL was closed. Helper stopped.");
        } else {
            SetStatus(L"LensTL exited with code " + std::to_wstring(code) + L". Helper stopped.");
        }
        RefreshUi();
        return;
    }

    if (g_helperProc && !ProcessAlive(g_helperProc)) {
        CloseHandle(g_helperProc);
        g_helperProc = nullptr;
        if (g_helperJob) {
            CloseHandle(g_helperJob);
            g_helperJob = nullptr;
        }
        SetStatus(L"The translation helper stopped unexpectedly. Stop and Start to restart it.");
        RefreshUi();
    }
}

void ShowTrayMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const bool stopped = g_state == State::Stopped;
    const bool canStart = stopped && SetupReady();
    const bool canStop = g_state == State::Starting || g_state == State::Running;
    AppendMenuW(menu, MF_STRING, kCmdShow, L"Show LensTL Launcher");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (canStart ? 0 : MF_GRAYED), kCmdStart, L"Start LensTL");
    AppendMenuW(menu, MF_STRING | (canStop ? 0 : MF_GRAYED), kCmdStop, L"Stop LensTL");
    AppendMenuW(menu, MF_STRING | (stopped ? 0 : MF_GRAYED), kCmdSetup, L"Setup / Repair");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, L"Exit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void AddTrayIcon(HWND hwnd) {
    g_nid = {};
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = kTrayIconId;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = kTrayMessage;
    g_nid.hIcon = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    if (!g_nid.hIcon) {
        g_nid.hIcon = static_cast<HICON>(LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 0, 0,
                                                   LR_DEFAULTSIZE));
    }
    lstrcpynW(g_nid.szTip, L"LensTL Launcher", ARRAYSIZE(g_nid.szTip));
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &g_nid) != FALSE;
}

void RemoveTrayIcon() {
    if (g_trayAdded) {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_trayAdded = false;
    }
    if (g_nid.hIcon) {
        DestroyIcon(g_nid.hIcon);
        g_nid.hIcon = nullptr;
    }
}

void ShowMainWindow(HWND hwnd) {
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

HWND MakeControl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle, int x, int y,
                 int w, int h, int id, HFONT font) {
    HWND c = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_inst, nullptr);
    if (c && font) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return c;
}

void FillRoundRect(HDC dc, const RECT& r, COLORREF fill, COLORREF border, int radius) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

// Owner-drawn buttons, checkbox, tab buttons and combo list items (dark theme).
void DrawOwnerControl(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    const UINT id = dis->CtlID;

    if (dis->CtlType == ODT_COMBOBOX) {
        const bool sel = (dis->itemState & ODS_SELECTED) != 0;
        HBRUSH bg = CreateSolidBrush(sel ? RGB(56, 62, 78) : kColAlt);
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        wchar_t buf[512] = {};
        if (dis->itemID == static_cast<UINT>(-1)) GetWindowTextW(dis->hwndItem, buf, 512);
        else SendMessageW(dis->hwndItem, CB_GETLBTEXT, dis->itemID, reinterpret_cast<LPARAM>(buf));
        HFONT font = reinterpret_cast<HFONT>(SendMessageW(dis->hwndItem, WM_GETFONT, 0, 0));
        HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, (dis->itemState & ODS_DISABLED) ? kColDisabled : kColText);
        RECT tr = rc;
        tr.left += 8;
        tr.right -= 4;
        DrawTextW(dc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (old) SelectObject(dc, old);
        return;
    }
    if (dis->CtlType != ODT_BUTTON) return;

    const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    SetBkMode(dc, TRANSPARENT);
    HFONT font = reinterpret_cast<HFONT>(SendMessageW(dis->hwndItem, WM_GETFONT, 0, 0));
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;

    if (id == kIdTabMain || id == kIdTabHotkeys) {
        const bool active = (id == kIdTabMain) ? (g_currentTab == 0) : (g_currentTab == 1);
        HBRUSH bg = CreateSolidBrush(active ? kColAlt : kColBg);
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SetTextColor(dc, active ? kColText : kColMuted);
        DrawTextW(dc, (id == kIdTabMain) ? L"Main" : L"Hotkeys", -1, &rc,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (active) {
            RECT bar{rc.left + 8, rc.bottom - 3, rc.right - 8, rc.bottom};
            HBRUSH ab = CreateSolidBrush(kColAccent);
            FillRect(dc, &bar, ab);
            DeleteObject(ab);
        }
        if (oldFont) SelectObject(dc, oldFont);
        return;
    }

    if (id == kIdAutoFont || id == kIdSubs) {
        const bool checked = (id == kIdAutoFont) ? g_autoFont : g_subtitles;
        FillRect(dc, &rc, g_bgBrush);
        const int box = 14;
        const int top = rc.top + (rc.bottom - rc.top - box) / 2;
        RECT b{rc.left + 1, top, rc.left + 1 + box, top + box};
        FillRoundRect(dc, b, disabled ? RGB(40, 42, 46) : (checked ? kColAccent : kColAlt),
                      disabled ? kColBorder : (checked ? kColAccent : RGB(100, 103, 110)), 6);
        if (checked) {
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
            HGDIOBJ op = SelectObject(dc, pen);
            const int cx = (b.left + b.right) / 2;
            const int cy = (b.top + b.bottom) / 2;
            MoveToEx(dc, cx - 3, cy, nullptr);
            LineTo(dc, cx - 1, cy + 2);
            LineTo(dc, cx + 3, cy - 2);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        wchar_t text[160] = {};
        GetWindowTextW(dis->hwndItem, text, 160);
        RECT tr = rc;
        tr.left = b.right + 7;
        SetTextColor(dc, disabled ? kColDisabled : kColText);
        DrawTextW(dc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (oldFont) SelectObject(dc, oldFont);
        return;
    }

    // Push buttons: Refresh, Start, Stop, Setup / Repair.
    const COLORREF bg = disabled ? RGB(38, 40, 44) : (pressed ? kColBtnPressed : kColBtn);
    COLORREF border = disabled ? RGB(52, 54, 59) : kColBorder;
    if (!disabled && (id == kCmdStart || (dis->itemState & ODS_DEFAULT))) border = kColAccent;
    FillRoundRect(dc, rc, bg, border, 8);
    wchar_t text[128] = {};
    GetWindowTextW(dis->hwndItem, text, 128);
    SetTextColor(dc, disabled ? kColDisabled : kColText);
    DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (oldFont) SelectObject(dc, oldFont);
}

// Dark combo box: custom-paints the closed field/arrow; the dropdown list items use DrawOwnerControl.
LRESULT CALLBACK DarkComboProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    WNDPROC old = (h == g_combo) ? g_comboOldProc : (h == g_langCombo ? g_langComboOldProc : nullptr);
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc{};
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_altBrush);
        const bool enabled = IsWindowEnabled(h) != FALSE;
        const bool focused = GetFocus() == h;
        HPEN pen = CreatePen(PS_SOLID, 1, focused ? kColAccent : kColBorder);
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, rc.left, rc.top, rc.right, rc.bottom);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(pen);

        wchar_t buf[512] = {};
        GetWindowTextW(h, buf, 512);
        HFONT font = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0));
        HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, enabled ? kColText : kColDisabled);
        RECT tr = rc;
        tr.left += 8;
        tr.right -= 24;
        DrawTextW(dc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        const int ax = rc.right - 14;
        const int ay = (rc.top + rc.bottom) / 2;
        HPEN apen = CreatePen(PS_SOLID, 1, enabled ? kColText : kColDisabled);
        SelectObject(dc, apen);
        MoveToEx(dc, ax - 4, ay - 2, nullptr);
        LineTo(dc, ax, ay + 2);
        LineTo(dc, ax + 4, ay - 2);
        if (old) SelectObject(dc, old);
        DeleteObject(apen);
        EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        if (old) CallWindowProcW(old, h, msg, wParam, lParam);
        InvalidateRect(h, nullptr, TRUE);
        return 0;
    }
    if (old) return CallWindowProcW(old, h, msg, wParam, lParam);
    return DefWindowProcW(h, msg, wParam, lParam);
}

// Dark trackbar: draws the track, filled portion and round thumb itself.
LRESULT HandleTrackbarCustomDraw(const NMCUSTOMDRAW* cd) {
    if (cd->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
    if (cd->dwDrawStage != CDDS_ITEMPREPAINT) return CDRF_DODEFAULT;
    if (cd->dwItemSpec == TBCD_CHANNEL) {
        HWND tb = cd->hdr.hwndFrom;
        HDC dc = cd->hdc;
        RECT rc{};
        GetClientRect(tb, &rc);
        FillRect(dc, &rc, g_bgBrush);
        const int minp = static_cast<int>(SendMessageW(tb, TBM_GETRANGEMIN, 0, 0));
        const int maxp = static_cast<int>(SendMessageW(tb, TBM_GETRANGEMAX, 0, 0));
        const int pos = static_cast<int>(SendMessageW(tb, TBM_GETPOS, 0, 0));
        const bool enabled = IsWindowEnabled(tb) != FALSE;
        const int x0 = rc.left + 8;
        const int x1 = rc.right - 8;
        const int cy = (rc.top + rc.bottom) / 2;
        const double t = maxp > minp ? static_cast<double>(pos - minp) / (maxp - minp) : 0.0;
        const int tx = x0 + static_cast<int>(t * (x1 - x0));

        HPEN penBg = CreatePen(PS_SOLID, 4, enabled ? RGB(70, 72, 78) : RGB(52, 54, 58));
        HGDIOBJ op = SelectObject(dc, penBg);
        MoveToEx(dc, x0, cy, nullptr);
        LineTo(dc, x1, cy);
        HPEN penFill = CreatePen(PS_SOLID, 4, enabled ? kColAccent : RGB(80, 84, 92));
        SelectObject(dc, penFill);
        MoveToEx(dc, x0, cy, nullptr);
        LineTo(dc, tx, cy);

        HBRUSH br = CreateSolidBrush(enabled ? kColAccent : RGB(90, 94, 102));
        HPEN penThumb = CreatePen(PS_SOLID, 2, enabled ? RGB(230, 235, 255) : RGB(120, 124, 132));
        HGDIOBJ ob = SelectObject(dc, br);
        SelectObject(dc, penThumb);
        Ellipse(dc, tx - 7, cy - 7, tx + 7, cy + 7);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(penBg);
        DeleteObject(penFill);
        DeleteObject(penThumb);
        DeleteObject(br);
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_SKIPDEFAULT;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_hwnd = hwnd;
            // Dark title bar (20 = Win10 2004+, 19 = older builds).
            BOOL darkTitle = TRUE;
            DwmSetWindowAttribute(hwnd, 20, &darkTitle, sizeof(darkTitle));
            DwmSetWindowAttribute(hwnd, 19, &darkTitle, sizeof(darkTitle));
            LoadSettings();

            g_fontTitle = CreateFontW(-18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            g_fontNormal = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            g_fontSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

            g_title = MakeControl(hwnd, L"STATIC", L"LensTL Launcher", SS_LEFT, 0, 20, 14, 400, 28, 0, g_fontTitle);
            g_status = MakeControl(hwnd, L"STATIC", L"", SS_LEFT, 0, 20, 44, 400, 44, 0, g_fontNormal);

            g_tabMain = MakeControl(hwnd, L"BUTTON", L"Main", BS_OWNERDRAW | WS_TABSTOP, 0, 16, 78, 96, 28,
                                    kIdTabMain, g_fontNormal);
            g_tabHotkeys = MakeControl(hwnd, L"BUTTON", L"Hotkeys", BS_OWNERDRAW | WS_TABSTOP, 0, 114, 78, 96, 28,
                                       kIdTabHotkeys, g_fontNormal);

            auto addMain = [&](HWND c) {
                g_mainPage.push_back(c);
                return c;
            };
            auto addHot = [&](HWND c) {
                g_hotkeyPage.push_back(c);
                return c;
            };

            // ---- Main tab ----
            addMain(MakeControl(hwnd, L"STATIC", L"Show translations over:", SS_LEFT, 0, 28, 108, 300, 16, 0,
                                g_fontSmall));
            g_combo = addMain(MakeControl(hwnd, L"COMBOBOX", nullptr,
                                          CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL |
                                              WS_TABSTOP,
                                          0, 28, 126, 310, 240, kIdTargetCombo, g_fontSmall));
            if (g_combo) {
                g_comboOldProc = reinterpret_cast<WNDPROC>(
                    SetWindowLongPtrW(g_combo, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&DarkComboProc)));
                SendMessageW(g_combo, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), 24);
                SendMessageW(g_combo, CB_SETITEMHEIGHT, 0, 22);
            }
            g_btnRefresh = addMain(MakeControl(hwnd, L"BUTTON", L"Refresh", BS_OWNERDRAW | WS_TABSTOP, 0, 344, 125,
                                               68, 26, kIdRefresh, g_fontSmall));

            g_chkAuto = addMain(MakeControl(hwnd, L"BUTTON", L"Auto-fit font to the text box",
                                            BS_OWNERDRAW | WS_TABSTOP, 0, 28, 156, 300, 18, kIdAutoFont,
                                            g_fontSmall));
            addMain(MakeControl(hwnd, L"STATIC", L"Font size:", SS_LEFT, 0, 28, 180, 68, 16, 0, g_fontSmall));
            g_sliderFont = addMain(MakeControl(hwnd, L"msctls_trackbar32", nullptr,
                                               TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 0, 98, 174, 232, 26,
                                               kIdFontSlider, g_fontSmall));
            g_lblFont = addMain(MakeControl(hwnd, L"STATIC", L"Auto", SS_LEFT, 0, 336, 180, 70, 16, 0, g_fontSmall));
            addMain(MakeControl(hwnd, L"STATIC", L"Background opacity:", SS_LEFT, 0, 28, 206, 118, 16, 0,
                                g_fontSmall));
            g_sliderOpacity = addMain(MakeControl(hwnd, L"msctls_trackbar32", nullptr,
                                                  TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 0, 146, 200, 184, 26,
                                                  kIdOpacitySlider, g_fontSmall));
            g_lblOpacity = addMain(MakeControl(hwnd, L"STATIC", L"75%", SS_LEFT, 0, 336, 206, 70, 16, 0,
                                               g_fontSmall));

            addMain(MakeControl(hwnd, L"STATIC", L"Language:", SS_LEFT, 0, 28, 236, 110, 16, 0, g_fontSmall));
            g_langCombo = addMain(MakeControl(hwnd, L"COMBOBOX", nullptr,
                                              CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL |
                                                  WS_TABSTOP,
                                              0, 146, 232, 184, 160, kIdLangCombo, g_fontSmall));
            if (g_langCombo) {
                g_langComboOldProc = reinterpret_cast<WNDPROC>(
                    SetWindowLongPtrW(g_langCombo, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&DarkComboProc)));
                SendMessageW(g_langCombo, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), 24);
                SendMessageW(g_langCombo, CB_SETITEMHEIGHT, 0, 22);
                for (const auto& l : kLanguages) {
                    SendMessageW(g_langCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.name));
                }
                SendMessageW(g_langCombo, CB_SETCURSEL, g_lang, 0);
            }

            g_btnStart = addMain(MakeControl(hwnd, L"BUTTON", L"Start", BS_OWNERDRAW | WS_TABSTOP, 0, 28, 272,
                                             120, 32, kCmdStart, g_fontNormal));
            g_btnStop = addMain(MakeControl(hwnd, L"BUTTON", L"Stop", BS_OWNERDRAW | WS_TABSTOP, 0, 156, 272, 120,
                                            32, kCmdStop, g_fontNormal));
            g_btnSetup = addMain(MakeControl(hwnd, L"BUTTON", L"Setup / Repair", BS_OWNERDRAW | WS_TABSTOP, 0, 284,
                                             272, 128, 32, kCmdSetup, g_fontNormal));
            g_chkSubs = addMain(MakeControl(hwnd, L"BUTTON", L"Auto subtitles from audio (speech to English)",
                                            BS_OWNERDRAW | WS_TABSTOP, 0, 28, 316, 384, 18, kIdSubs, g_fontSmall));

            // ---- Hotkeys tab ----
            struct HkRow {
                const wchar_t* label;
                int id;
                const wchar_t* value;
            };
            const HkRow rows[5] = {
                {L"Start LensTL:", kIdHkStart, g_hkStart.c_str()},
                {L"Stop LensTL:", kIdHkStop, g_hkStop.c_str()},
                {L"Toggle overlay on/off:", kIdHkToggle, g_hkToggle.c_str()},
                {L"Force rescan:", kIdHkRefresh, g_hkRefresh.c_str()},
                {L"Quit LensTL:", kIdHkQuit, g_hkQuit.c_str()},
            };
            int rowY = 108;
            for (int i = 0; i < 5; ++i) {
                addHot(MakeControl(hwnd, L"STATIC", rows[i].label, SS_LEFT, 0, 28, rowY + 3, 160, 18, 0,
                                   g_fontSmall));
                HWND e = addHot(MakeControl(hwnd, L"EDIT", rows[i].value, ES_LEFT | ES_AUTOHSCROLL | WS_TABSTOP,
                                            WS_EX_CLIENTEDGE, 190, rowY, 140, 22, rows[i].id, g_fontSmall));
                g_hkEdits[i] = e;
                if (e) {
                    g_hkOldProc[i] = reinterpret_cast<WNDPROC>(
                        SetWindowLongPtrW(e, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HotkeyEditProc)));
                }
                rowY += 28;
            }
            g_hkNote = addHot(MakeControl(
                hwnd, L"STATIC",
                L"Click a box and press the keys you want (e.g. CTRL+ALT+S).\r\n"
                L"Start / Stop work from anywhere; Toggle, Rescan and Quit apply when LensTL starts.",
                SS_LEFT, 0, 28, 252, 384, 52, 0, g_fontSmall));

            g_hint = MakeControl(hwnd, L"STATIC",
                                 L"LensTL follows the selected app window: the overlay only appears while that app is "
                                 L"in front and moves with it. Choose Full screen to cover the whole monitor. "
                                 L"Close this window to keep LensTL running in the system tray.",
                                 SS_LEFT, 0, 20, 348, 400, 66, 0, g_fontSmall);

            for (HWND c : g_hotkeyPage) {
                if (c) ShowWindow(c, SW_HIDE);
            }
            g_currentTab = 0;

            if (g_sliderFont) {
                SendMessageW(g_sliderFont, TBM_SETRANGE, TRUE, MAKELPARAM(10, 48));
                SendMessageW(g_sliderFont, TBM_SETPAGESIZE, 0, 4);
                SendMessageW(g_sliderFont, TBM_SETPOS, TRUE, g_fontPx);
            }
            if (g_sliderOpacity) {
                SendMessageW(g_sliderOpacity, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
                SendMessageW(g_sliderOpacity, TBM_SETPAGESIZE, 0, 10);
                SendMessageW(g_sliderOpacity, TBM_SETPOS, TRUE, g_bgOpacity);
            }
            UpdateSettingLabels();

            RefreshTargetList();

            const DepStatus deps = CheckDependencies();
            if (!deps.AllOk()) {
                SetStatus(L"Missing: " + deps.MissingList() + L". Click Setup / Repair to install.");
            } else {
                SetStatus(L"Stopped. Click Start to launch LensTL.");
            }
            RefreshUi();
            RegisterLauncherHotkeys();
            return 0;
        }
        case WM_ERASEBKGND: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(dc, &rc, g_bgBrush ? g_bgBrush : static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            return 1;
        }
        case WM_CTLCOLORSTATIC: {
            // Labels on the dark window background.
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, kColBg);
            SetTextColor(dc, kColText);
            return reinterpret_cast<LRESULT>(g_bgBrush);
        }
        case WM_CTLCOLORBTN: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, kColBg);
            SetTextColor(dc, kColText);
            return reinterpret_cast<LRESULT>(g_bgBrush);
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, kColAlt);
            SetTextColor(dc, kColText);
            return reinterpret_cast<LRESULT>(g_altBrush);
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (dis) DrawOwnerControl(dis);
            return TRUE;
        }
        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (mis && (mis->CtlID == kIdTargetCombo || mis->CtlID == kIdLangCombo)) {
                mis->itemHeight = 22;
                return TRUE;
            }
            return FALSE;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == kIdTabMain || id == kIdTabHotkeys) {
                if (HIWORD(wParam) == BN_CLICKED) {
                    const int sel = (id == kIdTabHotkeys) ? 1 : 0;
                    if (sel != g_currentTab) {
                        if (g_currentTab == 1) ApplyHotkeysFromUi();
                        g_currentTab = sel;
                        SwitchTab();
                        SetFocus(sel == 0 ? g_tabMain : g_tabHotkeys);
                    }
                }
                return 0;
            }
            if (id == kIdRefresh) {
                if (HIWORD(wParam) == BN_CLICKED && g_state == State::Stopped) RefreshTargetList();
                return 0;
            }
            if (id == kIdLangCombo) {
                if (HIWORD(wParam) == CBN_SELCHANGE && g_state == State::Stopped) {
                    g_lang = std::clamp<int>(static_cast<int>(SendMessageW(g_langCombo, CB_GETCURSEL, 0, 0)), 0, 3);
                    SaveSettings();
                    std::wstring reason;
                    SetStatus(SetupReady(&reason) ? L"Stopped. Click Start to launch LensTL." : reason);
                    RefreshUi();
                    InvalidateRect(g_langCombo, nullptr, TRUE);
                }
                return 0;
            }
            if (id == kIdAutoFont || id == kIdSubs) {
                if (HIWORD(wParam) == BN_CLICKED) {
                    if (id == kIdAutoFont) g_autoFont = !g_autoFont;
                    else g_subtitles = !g_subtitles;
                    UpdateSettingLabels();
                    SaveSettings();
                    if (g_state == State::Stopped) {
                        std::wstring reason;
                        SetStatus(SetupReady(&reason) ? L"Stopped. Click Start to launch LensTL." : reason);
                    }
                    RefreshUi();
                    if (g_chkAuto) InvalidateRect(g_chkAuto, nullptr, TRUE);
                    if (g_chkSubs) InvalidateRect(g_chkSubs, nullptr, TRUE);
                }
                return 0;
            }
            if (id >= kIdHkStart && id <= kIdHkQuit) {
                if (HIWORD(wParam) == EN_SETFOCUS) {
                    // Temporarily release Start/Stop hotkeys so the combination can be captured.
                    UnregisterLauncherHotkeys();
                    SendMessageW(reinterpret_cast<HWND>(lParam), EM_SETSEL, 0, -1);
                } else if (HIWORD(wParam) == EN_KILLFOCUS) {
                    ApplyHotkeysFromUi();
                }
                return 0;
            }
            switch (id) {
                case kCmdStart: DoStart(); break;
                case kCmdStop: DoStop(); break;
                case kCmdSetup: DoSetup(); break;
                case kCmdShow: ShowMainWindow(hwnd); break;
                case kCmdExit:
                    StopAll();
                    RemoveTrayIcon();
                    DestroyWindow(hwnd);
                    break;
                default: break;
            }
            return 0;
        }
        case WM_HSCROLL: {
            if (reinterpret_cast<HWND>(lParam) == g_sliderFont) {
                g_fontPx = std::clamp<int>(static_cast<int>(SendMessageW(g_sliderFont, TBM_GETPOS, 0, 0)), 10, 48);
                UpdateSettingLabels();
            } else if (reinterpret_cast<HWND>(lParam) == g_sliderOpacity) {
                g_bgOpacity = std::clamp<int>(static_cast<int>(SendMessageW(g_sliderOpacity, TBM_GETPOS, 0, 0)), 0, 100);
                UpdateSettingLabels();
            }
            if (LOWORD(wParam) == TB_ENDTRACK) SaveSettings();
            return 0;
        }
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lParam);
            if (nm && nm->code == NM_CUSTOMDRAW &&
                (nm->hwndFrom == g_sliderFont || nm->hwndFrom == g_sliderOpacity)) {
                return HandleTrackbarCustomDraw(reinterpret_cast<NMCUSTOMDRAW*>(lParam));
            }
            return 0;
        }
        case WM_HOTKEY: {
            if (wParam == kHotkeyStartId) {
                if (g_state == State::Stopped) DoStart();
            } else if (wParam == kHotkeyStopId) {
                if (g_state == State::Starting || g_state == State::Running) DoStop();
            }
            return 0;
        }
        case kTrayMessage: {
            const UINT ev = LOWORD(lParam);
            if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                ShowTrayMenu(hwnd);
            } else if (ev == WM_LBUTTONDBLCLK) {
                ShowMainWindow(hwnd);
            }
            return 0;
        }
        case WM_TIMER: {
            if (wParam == kTimerStart) {
                DoLaunchLensTL();
            } else if (wParam == kTimerPoll) {
                PollProcesses();
            }
            return 0;
        }
        case WM_CLOSE:
            // Hide to the tray instead of quitting; the app keeps running in the background.
            // Move focus off a hotkey edit first so its value is applied and Start/Stop hotkeys re-register.
            if (g_currentTab == 1 && g_tabHotkeys) SetFocus(g_tabHotkeys);
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        case WM_DESTROY:
            UnregisterLauncherHotkeys();
            SaveSettings();
            if (g_bgBrush) {
                DeleteObject(g_bgBrush);
                g_bgBrush = nullptr;
            }
            if (g_altBrush) {
                DeleteObject(g_altBrush);
                g_altBrush = nullptr;
            }
            if (g_setupProc) {
                CloseHandle(g_setupProc);
                g_setupProc = nullptr;
            }
            RemoveTrayIcon();
            if (g_fontTitle) DeleteObject(g_fontTitle);
            if (g_fontNormal) DeleteObject(g_fontNormal);
            if (g_fontSmall) DeleteObject(g_fontSmall);
            PostQuitMessage(0);
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

// Dark mode for the common controls (undocumented uxtheme SetPreferredAppMode; Win10 1903+ / Win11).
void EnableDarkTheme() {
    HMODULE uxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!uxtheme) return;
    using SetPreferredAppModeFn = int(__stdcall*)(int);
    auto setMode = reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    if (setMode) setMode(2);  // 2 = ForceDark
    using FlushMenuThemesFn = void(__stdcall*)();
    auto flush = reinterpret_cast<FlushMenuThemesFn>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136)));
    if (flush) flush();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    // Single instance: if the launcher is already running (maybe hidden in the tray), show it instead.
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\LensTL_Launcher_SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(kClassName, nullptr)) {
            ShowMainWindow(existing);
        }
        CloseHandle(mutex);
        return 0;
    }

    g_inst = inst;
    EnableDarkTheme();
    g_bgBrush = CreateSolidBrush(kColBg);
    g_altBrush = CreateSolidBrush(kColAlt);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES};
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &WndProc;
    wc.hInstance = inst;
    wc.hIcon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 0, 0,
                                             LR_DEFAULTSIZE | LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = g_bgBrush;
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    // Fixed-size window (client 440 x 424).
    RECT rc{0, 0, 440, 424};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int x = work.left + ((work.right - work.left) - w) / 2;
    const int y = work.top + ((work.bottom - work.top) - h) / 2;

    HWND hwnd = CreateWindowExW(0, kClassName, kWindowTitle, style, x, y, w, h, nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    AddTrayIcon(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    StopAll();
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return 0;
}
