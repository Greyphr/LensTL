#include "pipeline.h"

#include <dwmapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <winrt/Windows.Foundation.h>

#include "capture.h"
#include "frame_utils.h"
#include "grouping.h"
#include "language_filter.h"

namespace {

void DebugLog(const std::wstring& msg, bool truncate = false) {
    static bool enabled = [] {
        wchar_t buf[8]{};
        return !(GetEnvironmentVariableW(L"LENSTL_DEBUG_LOG", buf, 8) > 0 && buf[0] == L'0');
    }();
    if (!enabled) return;

    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring path(exe);
    auto slash = path.find_last_of(L"\\/");
    path = (slash == std::wstring::npos ? L"." : path.substr(0, slash + 1)) + L"LensTL_debug.log";

    if (!truncate) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
            auto sz = (static_cast<unsigned long long>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            if (sz > 4ull * 1024 * 1024) return;
        }
    }

    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), truncate ? L"w, ccs=UTF-8" : L"a, ccs=UTF-8") == 0 && f) {
        fwprintf(f, L"%ls\n", msg.c_str());
        fclose(f);
    }
}

std::wstring RectText(const RECT& r) {
    return L"(" + std::to_wstring(r.left) + L"," + std::to_wstring(r.top) + L" " +
           std::to_wstring(r.right - r.left) + L"x" + std::to_wstring(r.bottom - r.top) + L")";
}

constexpr double REGION_CHANGED_THRESHOLD = 0.15;
constexpr int ERROR_BACKOFF_MS = 3000;

bool SameBlocks(const std::vector<TextBlock>& a, const std::vector<TextBlock>& b) {
    if (a.size() != b.size()) return false;
    for (const auto& x : a) {
        bool found = false;
        for (const auto& y : b) {
            if (x.source == y.source && abs(x.rect.left - y.rect.left) < 8 &&
                abs(x.rect.top - y.rect.top) < 8) {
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

void ApplyRegion(const Config& cfg, const RECT& base, RECT& area, POINT& origin) {
    int mw = base.right - base.left;
    int mh = base.bottom - base.top;
    int rx = 0, ry = 0, rw = mw, rh = mh;

    if (cfg.regionW > 0 && cfg.regionH > 0) {
        rx = std::clamp(cfg.regionX, 0, mw - 1);
        ry = std::clamp(cfg.regionY, 0, mh - 1);
        rw = std::min(cfg.regionW, mw - rx);
        rh = std::min(cfg.regionH, mh - ry);
    }
    origin = {rx, ry};
    area = {base.left + rx, base.top + ry, base.left + rx + rw, base.top + ry + rh};
}

bool GetWindowArea(HWND target, const Config& cfg, RECT& base, RECT& area, POINT& origin) {
    if (!target || !IsWindow(target) || !IsWindowVisible(target) || IsIconic(target)) return false;
    RECT cr{};
    if (!GetClientRect(target, &cr)) return false;
    POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
    if (!ClientToScreen(target, &tl) || !ClientToScreen(target, &br)) return false;
    if (br.x <= tl.x || br.y <= tl.y) return false;
    base = {tl.x, tl.y, br.x, br.y};
    ApplyRegion(cfg, base, area, origin);
    return area.right > area.left && area.bottom > area.top;
}

bool IsTargetForeground(HWND target) {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HWND root = GetAncestor(target, GA_ROOT);
    if (!root) return false;
    if (fg == root || GetAncestor(fg, GA_ROOT) == root) return true;
    return GetAncestor(fg, GA_ROOTOWNER) == root;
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
    if (cfg_.lang != Lang::De) {
        overlay_.SetBlocks(blocks, origin_);
        return;
    }
    // English left unchanged by the German translator is not covered.
    std::vector<TextBlock> shown;
    for (const auto& b : blocks) {
        if (!SameText(b.source, b.translated)) shown.push_back(b);
    }
    overlay_.SetBlocks(shown, origin_);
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
    // On Windows 10 builds before 2004 there is no WDA_EXCLUDEFROMCAPTURE: the overlay is hidden for
    // the duration of each screen grab instead (DwmFlush so the hidden frame is composed first).
    // Use a slightly slower poll there so the brief hide doesn't blink too often.
    const bool legacyCapture = overlay_.LegacyHideCapture();
    const int scanMs = legacyCapture ? std::max(cfg_.scanIntervalMs, 250) : cfg_.scanIntervalMs;
    DebugLog(L"--- Run start target=" + std::to_wstring(reinterpret_cast<unsigned long long>(targetHwnd_)) +
             L" area=" + RectText(area_) + L" autoFont=" + (cfg_.autoFontSize ? L"1" : L"0") +
             L" fontPx=" + std::to_wstring(cfg_.fontPx) + L" opacity=" + std::to_wstring(cfg_.bgOpacityPct) +
             L" legacyCapture=" + std::to_wstring(legacyCapture ? 1 : 0) + L" scanMs=" + std::to_wstring(scanMs),
             true);

    Frame frame;
    std::vector<TextBlock> current;
    std::vector<uint8_t> lastGrid;
    bool targetActive = false;

    // Auto subtitles: audio -> speech recognition -> English subtitle bar, shown only when no on-screen
    // OCR translation is active (so a video with its own subtitles keeps using the OCR translation).
    bool subStarted = false;
    std::wstring shownSubtitle;
    auto lastSubStart = std::chrono::steady_clock::time_point{};
    auto lastSubPoll = std::chrono::steady_clock::time_point{};
    auto lastOcrChange = std::chrono::steady_clock::time_point{};
    auto updateSubtitles = [&]() {
        if (!cfg_.subtitles) return;
        const auto now = std::chrono::steady_clock::now();
        if (!subStarted) {
            if (now - lastSubStart < std::chrono::seconds(2)) return;
            lastSubStart = now;
            std::wstring lang = SourceCode(cfg_.lang);
            for (auto& c : lang) c = static_cast<wchar_t>(towlower(c));
            std::wstring err;
            if (translator_.StartSubtitles(lang, err)) {
                subStarted = true;
                DebugLog(L"Subtitles started (" + lang + L")");
            } else {
                DebugLog(L"Subtitles start failed: " + err);
            }
            return;
        }
        if (now - lastSubPoll < std::chrono::milliseconds(250)) return;
        lastSubPoll = now;
        int seq = 0, age = -1;
        std::wstring text, err;
        if (!translator_.FetchSubtitle(seq, text, age, err)) {
            DebugLog(L"Subtitle fetch failed: " + err);
            return;
        }
        const bool ocrActive = (now - lastOcrChange) < std::chrono::milliseconds(2500);
        const bool targetOk = !targetHwnd_ || targetActive;
        static int lastSubStateSeq = -1;
        if (seq != lastSubStateSeq) {
            lastSubStateSeq = seq;
            DebugLog(L"Subtitle state seq=" + std::to_wstring(seq) + L" age=" + std::to_wstring(age) +
                     L" ocrActive=" + (ocrActive ? L"1" : L"0") + L" targetOk=" + (targetOk ? L"1" : L"0") +
                     L" text=" + text);
        }
        std::wstring show;
        if (!text.empty() && age >= 0 && age < 6000 && !ocrActive && enabled_ && targetOk) show = text;
        if (show != shownSubtitle) {
            shownSubtitle = show;
            overlay_.SetSubtitle(show);
            DebugLog(show.empty() ? std::wstring(L"Subtitle hidden") : (L"Subtitle: " + show));
        }
    };

    // Adaptive scan pacing: wait only for whatever is left of scanIntervalMs after the previous
    // iteration's work (OCR/translation), so slow frames don't add an extra fixed delay.
    auto nextScan = std::chrono::steady_clock::now();
    while (!stop_) {
        const auto now = std::chrono::steady_clock::now();
        if (nextScan > now) {
            const int waitMs =
                static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(nextScan - now).count());
            if (waitMs > 0) WaitFor(waitMs);
        }
        if (stop_) break;
        nextScan = std::chrono::steady_clock::now() + std::chrono::milliseconds(scanMs);
        updateSubtitles();

        if (targetHwnd_) {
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
                bool baseChanged = !SameRect(base, targetBase_);
                bool areaChanged = !SameRect(area, area_);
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
            bool active = IsTargetForeground(targetHwnd_);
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
                force_ = true;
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
        bool force = force_.exchange(false);
        if (legacyCapture) overlay_.SetCaptureVisibility(false);
        if (legacyCapture) DwmFlush();
        const bool grabbed = capture.Grab(frame);
        if (legacyCapture) overlay_.SetCaptureVisibility(true);
        if (!grabbed) continue;

        bool pruned = false;
        for (size_t i = 0; i < current.size();) {
            auto sig = SampleRegion(frame, current[i].rect, 3);
            if (SigDiff(sig, current[i].sig) > REGION_CHANGED_THRESHOLD) {
                current.erase(current.begin() + static_cast<std::ptrdiff_t>(i));
                pruned = true;
            } else {
                ++i;
            }
        }
        if (pruned) Publish(current);

        auto grid = SampleRegion(frame, {0, 0, frame.width, frame.height}, 4);
        double changedPct = lastGrid.empty() ? 100.0 : SigDiff(grid, lastGrid) * 100.0;
        if (!force && !pruned && changedPct < cfg_.changeThresholdPct) continue;
        lastGrid = std::move(grid);

        const auto ocrStart = std::chrono::steady_clock::now();
        std::vector<OcrLine> lines = ocr_.Read(frame);
        const auto ocrMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - ocrStart)
                               .count();
        if (!lines.empty()) {
            std::wstring log = L"OCR raw (" + std::to_wstring(lines.size()) + L", " + std::to_wstring(ocrMs) + L" ms):";
            for (const auto& l : lines) log += L" [" + l.text + L" " + RectText(l.rect) + L"]";
            DebugLog(log);
        }
        lines.erase(std::remove_if(lines.begin(), lines.end(),
                                   [&](const OcrLine& l) {
                                       const int need = UsesSpaces(cfg_.lang) ? 2 : cfg_.minCjkChars;
                                       return CountSource(l.text, cfg_.lang) < need;
                                   }),
                    lines.end());
        std::vector<TextBlock> blocks = GroupLines(std::move(lines), UsesSpaces(cfg_.lang));
        if (!blocks.empty()) {
            std::wstring log = L"Blocks (" + std::to_wstring(blocks.size()) + L"):";
            for (const auto& b : blocks) log += L" [" + b.source + L" " + RectText(b.rect) + L"]";
            DebugLog(log);
        }

        if (SameBlocks(blocks, current)) continue;

        std::vector<std::wstring> sources;
        sources.reserve(blocks.size());
        for (const auto& b : blocks) sources.push_back(b.source);

        std::vector<std::wstring> translated;
        std::wstring err;
        const auto trStart = std::chrono::steady_clock::now();
        if (!translator_.Translate(sources, translated, err)) {
            DebugLog(L"Translate FAILED: " + err);
            overlay_.SetStatus(L"Translator: " + err);
            lastGrid.clear();
            WaitFor(ERROR_BACKOFF_MS);
            continue;
        }
        const auto trMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - trStart)
                              .count();
        overlay_.SetStatus(L"");
        {
            std::wstring log = L"Translated (" + std::to_wstring(trMs) + L" ms):";
            for (size_t i = 0; i < blocks.size(); ++i) log += L" [" + blocks[i].source + L" => " + translated[i] + L"]";
            DebugLog(log);
        }

        for (size_t i = 0; i < blocks.size(); ++i) {
            blocks[i].translated = translated[i];
            blocks[i].sig = SampleRegion(frame, blocks[i].rect, 3);
        }
        current = std::move(blocks);
        if (!current.empty()) lastOcrChange = std::chrono::steady_clock::now();
        Publish(current);
    }
    if (subStarted) translator_.StopSubtitles();
}
