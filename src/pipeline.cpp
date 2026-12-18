#include "pipeline.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <winrt/Windows.Foundation.h>

#include "capture.h"
#include "frame_utils.h"
#include "grouping.h"

namespace {

// Diagnostic log: LensTL_debug.log next to the exe. Truncated at every Run start, capped at ~4 MB.
// Set the environment variable LENSTL_DEBUG_LOG=0 to disable it.
void DebugLog(const std::wstring& msg, bool truncate = false) {
    static const bool enabled = []() {
        wchar_t buf[8] = {};
        if (GetEnvironmentVariableW(L"LENSTL_DEBUG_LOG", buf, 8) > 0 && buf[0] == L'0') return false;
        return true;
    }();
    if (!enabled) return;
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring p(exe);
    const size_t slash = p.find_last_of(L"\\/");
    p = (slash == std::wstring::npos ? L"." : p.substr(0, slash + 1)) + L"LensTL_debug.log";
    if (!truncate) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fad)) {
            const unsigned long long sz =
                (static_cast<unsigned long long>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            if (sz > 4ull * 1024 * 1024) return;
        }
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), truncate ? L"w, ccs=UTF-8" : L"a, ccs=UTF-8") == 0 && f) {
        fwprintf(f, L"%ls\n", msg.c_str());
        fclose(f);
    }
}

std::wstring RectText(const RECT& r) {
    return L"(" + std::to_wstring(r.left) + L"," + std::to_wstring(r.top) + L" " +
           std::to_wstring(r.right - r.left) + L"x" + std::to_wstring(r.bottom - r.top) + L")";
}

// A block's region counts as "changed" when more than this fraction of its samples moved.
constexpr double kRegionChangedFraction = 0.15;
// Pause after a DeepL/network error so we don't hammer the API.
constexpr int kErrorBackoffMs = 3000;

bool SameBlocks(const std::vector<TextBlock>& a, const std::vector<TextBlock>& b) {
    if (a.size() != b.size()) return false;
    for (const auto& x : a) {
        bool found = false;
        for (const auto& y : b) {
            if (x.source == y.source && std::abs(x.rect.left - y.rect.left) < 8 &&
                std::abs(x.rect.top - y.rect.top) < 8) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

bool SameRect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

// base = full rectangle in screen coordinates; area = capture region after optional [capture] region_*.
// origin = offset of the capture region inside the overlay window (which covers `base`).
void ApplyRegion(const Config& cfg, const RECT& base, RECT& area, POINT& origin) {
    const int mw = base.right - base.left;
    const int mh = base.bottom - base.top;
    int rx = 0, ry = 0, rw = mw, rh = mh;
    if (cfg.regionW > 0 && cfg.regionH > 0) {
        rx = std::clamp(cfg.regionX, 0, mw - 1);
        ry = std::clamp(cfg.regionY, 0, mh - 1);
        rw = std::min(cfg.regionW, mw - rx);
        rh = std::min(cfg.regionH, mh - ry);
    }
    origin = POINT{rx, ry};
    area = RECT{base.left + rx, base.top + ry, base.left + rx + rw, base.top + ry + rh};
}

// Client area of the followed application window, in screen coordinates.
bool GetWindowArea(HWND target, const Config& cfg, RECT& base, RECT& area, POINT& origin) {
    if (!target || !IsWindow(target) || !IsWindowVisible(target) || IsIconic(target)) return false;
    RECT cr{};
    if (!GetClientRect(target, &cr)) return false;
    POINT tl{cr.left, cr.top};
    POINT br{cr.right, cr.bottom};
    if (!ClientToScreen(target, &tl) || !ClientToScreen(target, &br)) return false;
    if (br.x <= tl.x || br.y <= tl.y) return false;
    base = RECT{tl.x, tl.y, br.x, br.y};
    ApplyRegion(cfg, base, area, origin);
    return area.right > area.left && area.bottom > area.top;
}

bool IsTargetForeground(HWND target) {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HWND targetRoot = GetAncestor(target, GA_ROOT);
    if (!targetRoot) return false;
    if (fg == targetRoot || GetAncestor(fg, GA_ROOT) == targetRoot) return true;
    // Owned dialogs / popups of the target app count as the same app.
    return GetAncestor(fg, GA_ROOTOWNER) == targetRoot;
}

}  // namespace

Pipeline::Pipeline(const Config& cfg, const RECT& monitor, Overlay& overlay, OcrReader& ocr,
                   Translator& translator, HWND targetWindow)
    : cfg_(cfg), overlay_(overlay), ocr_(ocr), translator_(translator), targetHwnd_(targetWindow) {
    if (targetHwnd_ && GetWindowArea(targetHwnd_, cfg_, targetBase_, area_, origin_)) {
        return;  // follow the selected app window
    }
    // Full-screen mode, or the target window is not available yet: start from the monitor.
    targetBase_ = monitor;
    ApplyRegion(cfg_, monitor, area_, origin_);
}

Pipeline::~Pipeline() { Stop(); }

void Pipeline::Start() {
    stop_ = false;
    thread_ = std::thread(&Pipeline::Run, this);
}

void Pipeline::Stop() {
    stop_ = true;
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Pipeline::ToggleEnabled() {
    const bool nowEnabled = !enabled_.load();
    enabled_ = nowEnabled;
    if (nowEnabled) {
        force_ = true;
    } else {
        overlay_.SetBlocks({}, origin_);
        overlay_.SetStatus(L"");
    }
    cv_.notify_all();
}

void Pipeline::ForceRefresh() {
    if (!enabled_) return;
    force_ = true;
    cv_.notify_all();
}

void Pipeline::WaitFor(int ms) {
    std::unique_lock<std::mutex> lk(mtx_);
    cv_.wait_for(lk, std::chrono::milliseconds(ms), [&] { return stop_.load() || force_.load(); });
}

void Pipeline::Publish(const std::vector<TextBlock>& blocks) {
    if (!enabled_) return;
    overlay_.SetBlocks(blocks, origin_);
}

void Pipeline::Run() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);

    ScreenCapture capture;
    bool captureOk = capture.Init(area_);
    if (!captureOk && !targetHwnd_) {
        overlay_.SetStatus(L"Screen capture failed to initialise");
        return;
    }
    if (targetHwnd_ && IsWindow(targetHwnd_)) overlay_.SetBounds(targetBase_);
    DebugLog(L"--- Run start target=" + std::to_wstring(reinterpret_cast<unsigned long long>(targetHwnd_)) +
             L" area=" + RectText(area_) + L" autoFont=" + (cfg_.autoFontSize ? L"1" : L"0") +
             L" fontPx=" + std::to_wstring(cfg_.fontPx) + L" opacity=" + std::to_wstring(cfg_.bgOpacityPct),
             true);

    Frame frame;
    std::vector<TextBlock> current;   // what the overlay is showing right now
    std::vector<uint8_t> lastGrid;    // whole-frame thumbnail from the last OCR run
    bool targetActive = false;

    while (!stop_) {
        WaitFor(cfg_.scanIntervalMs);
        if (stop_) break;

        if (targetHwnd_) {
            // Follow the selected application window: move the overlay/capture with it and only
            // translate while it is the foreground app. When hidden/minimized/not in front,
            // clear the overlay so the translation never appears over other apps.
            RECT base{}, area{};
            POINT origin{};
            if (!GetWindowArea(targetHwnd_, cfg_, base, area, origin)) {
                if (!current.empty() || !lastGrid.empty()) {
                    current.clear();
                    lastGrid.clear();
                    Publish(current);
                    overlay_.SetStatus(L"");
                }
                targetActive = false;
                force_ = false;
                continue;
            }
            if (!SameRect(base, targetBase_) || !SameRect(area, area_)) {
                const bool baseChanged = !SameRect(base, targetBase_);
                const bool areaChanged = !SameRect(area, area_);
                targetBase_ = base;
                area_ = area;
                origin_ = origin;
                if (baseChanged) overlay_.SetBounds(base);
                if (areaChanged) {
                    captureOk = capture.Init(area_);
                    current.clear();
                    lastGrid.clear();
                    Publish(current);
                    overlay_.SetStatus(L"");
                }
            }
            const bool active = IsTargetForeground(targetHwnd_);
            if (!active) {
                if (targetActive) {
                    current.clear();
                    lastGrid.clear();
                    Publish(current);
                    overlay_.SetStatus(L"");
                }
                targetActive = false;
                force_ = false;
                continue;
            }
            if (!targetActive) {
                targetActive = true;
                lastGrid.clear();
                force_ = true;  // scan right away when the user switches back to the app
                DebugLog(L"target active area=" + RectText(area_));
            }
        }

        if (!enabled_) {
            current.clear();
            lastGrid.clear();
            force_ = false;
            continue;
        }

        if (!captureOk) continue;
        const bool force = force_.exchange(false);
        if (!capture.Grab(frame)) continue;

        // 1) Page turned / text changed under an existing box? Remove that box immediately
        //    so the old English never sits on top of new Chinese.
        bool pruned = false;
        for (size_t i = 0; i < current.size();) {
            const auto sig = SampleRegion(frame, current[i].rect, 3);
            if (SigDiff(sig, current[i].sig) > kRegionChangedFraction) {
                current.erase(current.begin() + static_cast<std::ptrdiff_t>(i));
                pruned = true;
            } else {
                ++i;
            }
        }
        if (pruned) Publish(current);

        // 2) Has the screen changed enough to be worth running OCR?
        auto grid = SampleRegion(frame, RECT{0, 0, frame.width, frame.height}, 4);
        const double changedPct =
            lastGrid.empty() ? 100.0 : SigDiff(grid, lastGrid) * 100.0;
        if (!force && !pruned && changedPct < cfg_.changeThresholdPct) continue;
        lastGrid = std::move(grid);

        // 3) OCR -> keep Chinese lines -> group into paragraphs.
        std::vector<OcrLine> allLines = ocr_.Read(frame);
        if (!allLines.empty()) {
            std::wstring log = L"OCR raw (" + std::to_wstring(allLines.size()) + L"):";
            for (const auto& l : allLines) log += L" [" + l.text + L" " + RectText(l.rect) + L"]";
            DebugLog(log);
        }
        std::vector<OcrLine> lines = std::move(allLines);
        lines.erase(std::remove_if(lines.begin(), lines.end(),
                                   [&](const OcrLine& l) { return CountCjk(l.text) < cfg_.minCjkChars; }),
                    lines.end());
        std::vector<TextBlock> blocks = GroupLines(std::move(lines));
        if (!blocks.empty()) {
            std::wstring log = L"Blocks (" + std::to_wstring(blocks.size()) + L"):";
            for (const auto& b : blocks) log += L" [" + b.source + L" " + RectText(b.rect) + L"]";
            DebugLog(log);
        }

        if (SameBlocks(blocks, current)) continue;  // nothing new to show

        // 4) Translate (cached) and publish.
        std::vector<std::wstring> sources;
        sources.reserve(blocks.size());
        for (const auto& b : blocks) sources.push_back(b.source);

        std::vector<std::wstring> translated;
        std::wstring err;
        if (!translator_.Translate(sources, translated, err)) {
            DebugLog(L"Translate FAILED: " + err);
            overlay_.SetStatus(L"Translator: " + err);
            lastGrid.clear();  // retry on the next cycle
            WaitFor(kErrorBackoffMs);
            continue;
        }
        overlay_.SetStatus(L"");
        {
            std::wstring log = L"Translated:";
            for (size_t i = 0; i < blocks.size(); ++i) log += L" [" + blocks[i].source + L" => " + translated[i] + L"]";
            DebugLog(log);
        }

        for (size_t i = 0; i < blocks.size(); ++i) {
            blocks[i].translated = translated[i];
            blocks[i].sig = SampleRegion(frame, blocks[i].rect, 3);
        }
        current = std::move(blocks);
        Publish(current);
    }
}
