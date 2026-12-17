#include "pipeline.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>

#include <winrt/Windows.Foundation.h>

#include "capture.h"
#include "frame_utils.h"
#include "grouping.h"

namespace {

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

}  // namespace

Pipeline::Pipeline(const Config& cfg, const RECT& monitor, Overlay& overlay, OcrReader& ocr,
                   Translator& translator)
    : cfg_(cfg), overlay_(overlay), ocr_(ocr), translator_(translator) {
    const int mw = monitor.right - monitor.left;
    const int mh = monitor.bottom - monitor.top;
    int rx = 0, ry = 0, rw = mw, rh = mh;
    if (cfg.regionW > 0 && cfg.regionH > 0) {
        rx = std::clamp(cfg.regionX, 0, mw - 1);
        ry = std::clamp(cfg.regionY, 0, mh - 1);
        rw = std::min(cfg.regionW, mw - rx);
        rh = std::min(cfg.regionH, mh - ry);
    }
    origin_ = POINT{rx, ry};
    area_ = RECT{monitor.left + rx, monitor.top + ry, monitor.left + rx + rw, monitor.top + ry + rh};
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
    if (!capture.Init(area_)) {
        overlay_.SetStatus(L"Screen capture failed to initialise");
        return;
    }

    Frame frame;
    std::vector<TextBlock> current;   // what the overlay is showing right now
    std::vector<uint8_t> lastGrid;    // whole-frame thumbnail from the last OCR run

    while (!stop_) {
        WaitFor(cfg_.scanIntervalMs);
        if (stop_) break;

        if (!enabled_) {
            current.clear();
            lastGrid.clear();
            force_ = false;
            continue;
        }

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
        std::vector<OcrLine> lines = ocr_.Read(frame);
        lines.erase(std::remove_if(lines.begin(), lines.end(),
                                   [&](const OcrLine& l) { return CountCjk(l.text) < cfg_.minCjkChars; }),
                    lines.end());
        std::vector<TextBlock> blocks = GroupLines(std::move(lines));

        if (SameBlocks(blocks, current)) continue;  // nothing new to show

        // 4) Translate (cached) and publish.
        std::vector<std::wstring> sources;
        sources.reserve(blocks.size());
        for (const auto& b : blocks) sources.push_back(b.source);

        std::vector<std::wstring> translated;
        std::wstring err;
        if (!translator_.Translate(sources, translated, err)) {
            overlay_.SetStatus(L"Translator: " + err);
            lastGrid.clear();  // retry on the next cycle
            WaitFor(kErrorBackoffMs);
            continue;
        }
        overlay_.SetStatus(L"");

        for (size_t i = 0; i < blocks.size(); ++i) {
            blocks[i].translated = translated[i];
            blocks[i].sig = SampleRegion(frame, blocks[i].rect, 3);
        }
        current = std::move(blocks);
        Publish(current);
    }
}
