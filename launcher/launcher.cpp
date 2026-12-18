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

// Display settings (persisted in launcher.ini next to the exe).
bool g_autoFont = true;
int g_fontPx = 20;
int g_bgOpacity = 75;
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

    bool AllOk() const { return appFiles && ocr && vcRuntime && helperEnv; }

    std::wstring MissingList() const {
        std::wstring s;
        auto add = [&](const wchar_t* item) {
            if (!s.empty()) s += L", ";
            s += item;
        };
        if (!appFiles) add(L"LensTL program files");
        if (!ocr) add(L"Chinese OCR language");
        if (!vcRuntime) add(L"VC++ runtime");
        if (!helperEnv) add(L"helper (Python/model)");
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
    d.ocr = DirExists(ocrRoot + L"zh-cn") || DirExists(ocrRoot + L"zh-hans-cn");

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
    d.helperEnv = pkgs && DirExists(Join(helper, L"model")) && DirExists(Join(helper, L"tokenizer"));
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

void LoadSettings() {
    const std::wstring ini = LauncherIniPath();
    g_autoFont = GetPrivateProfileIntW(L"display", L"auto_font", 1, ini.c_str()) != 0;
    g_fontPx = std::clamp<int>(GetPrivateProfileIntW(L"display", L"font_px", 20, ini.c_str()), 10, 48);
    g_bgOpacity = std::clamp<int>(GetPrivateProfileIntW(L"display", L"bg_opacity", 75, ini.c_str()), 0, 100);
}

void SaveSettings() {
    const std::wstring ini = LauncherIniPath();
    WritePrivateProfileStringW(L"display", L"auto_font", g_autoFont ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"display", L"font_px", std::to_wstring(g_fontPx).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"display", L"bg_opacity", std::to_wstring(g_bgOpacity).c_str(), ini.c_str());
}

void UpdateSettingLabels() {
    if (g_lblFont) {
        const std::wstring t = g_autoFont ? L"Auto" : (std::to_wstring(g_fontPx) + L" px");
        SetWindowTextW(g_lblFont, t.c_str());
    }
    if (g_lblOpacity) SetWindowTextW(g_lblOpacity, (std::to_wstring(g_bgOpacity) + L"%").c_str());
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
    if (g_chkAuto) EnableWindow(g_chkAuto, stopped);
    if (g_sliderFont) EnableWindow(g_sliderFont, stopped && !g_autoFont);
    if (g_sliderOpacity) EnableWindow(g_sliderOpacity, stopped);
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

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_hwnd = hwnd;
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

            MakeControl(hwnd, L"STATIC", L"Show translations over:", SS_LEFT, 0, 20, 94, 400, 18, 0, g_fontNormal);
            g_combo = MakeControl(hwnd, L"COMBOBOX", nullptr, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 20, 116,
                                  324, 240, kIdTargetCombo, g_fontNormal);
            g_btnRefresh = MakeControl(hwnd, L"BUTTON", L"Refresh", BS_PUSHBUTTON | WS_TABSTOP, 0, 352, 115, 68, 26,
                                       kIdRefresh, g_fontSmall);

            // Display options: font sizing + background opacity.
            g_chkAuto = MakeControl(hwnd, L"BUTTON", L"Auto-fit font to the text box",
                                    BS_AUTOCHECKBOX | WS_TABSTOP, 0, 20, 146, 300, 20, kIdAutoFont, g_fontSmall);
            MakeControl(hwnd, L"STATIC", L"Font size:", SS_LEFT, 0, 20, 172, 70, 18, 0, g_fontSmall);
            g_sliderFont = MakeControl(hwnd, L"msctls_trackbar32", nullptr, TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
                                       0, 92, 166, 234, 26, kIdFontSlider, g_fontSmall);
            g_lblFont = MakeControl(hwnd, L"STATIC", L"Auto", SS_LEFT, 0, 334, 172, 70, 18, 0, g_fontSmall);
            MakeControl(hwnd, L"STATIC", L"Background opacity:", SS_LEFT, 0, 20, 200, 128, 18, 0, g_fontSmall);
            g_sliderOpacity = MakeControl(hwnd, L"msctls_trackbar32", nullptr, TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
                                          0, 150, 194, 176, 26, kIdOpacitySlider, g_fontSmall);
            g_lblOpacity = MakeControl(hwnd, L"STATIC", L"75%", SS_LEFT, 0, 334, 200, 70, 18, 0, g_fontSmall);

            g_btnStart = MakeControl(hwnd, L"BUTTON", L"Start", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 20, 232, 118,
                                     34, kCmdStart, g_fontNormal);
            g_btnStop = MakeControl(hwnd, L"BUTTON", L"Stop", BS_PUSHBUTTON | WS_TABSTOP, 0, 148, 232, 118, 34,
                                    kCmdStop, g_fontNormal);
            g_btnSetup = MakeControl(hwnd, L"BUTTON", L"Setup / Repair", BS_PUSHBUTTON | WS_TABSTOP, 0, 276, 232,
                                     144, 34, kCmdSetup, g_fontNormal);
            g_hint = MakeControl(hwnd, L"STATIC",
                                 L"LensTL follows the selected app window: the overlay only appears while that app is "
                                 L"in front and moves with it. Choose Full screen to cover the whole monitor. "
                                 L"Close this window to keep LensTL running in the system tray.",
                                 SS_LEFT, 0, 20, 276, 400, 66, 0, g_fontSmall);

            if (g_chkAuto) {
                SendMessageW(g_chkAuto, BM_SETCHECK, g_autoFont ? BST_CHECKED : BST_UNCHECKED, 0);
            }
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
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            // Draw static labels directly on the window background (no grey boxes).
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == kIdRefresh) {
                if (HIWORD(wParam) == BN_CLICKED && g_state == State::Stopped) RefreshTargetList();
                return 0;
            }
            if (id == kIdAutoFont) {
                if (HIWORD(wParam) == BN_CLICKED) {
                    g_autoFont = g_chkAuto && SendMessageW(g_chkAuto, BM_GETCHECK, 0, 0) == BST_CHECKED;
                    UpdateSettingLabels();
                    SaveSettings();
                    RefreshUi();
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
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        case WM_DESTROY:
            SaveSettings();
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
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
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
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    // Fixed-size window (client 440 x 352).
    RECT rc{0, 0, 440, 352};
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
