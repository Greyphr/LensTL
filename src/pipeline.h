#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "config.h"
#include "ocr.h"
#include "overlay.h"
#include "translator.h"

// Background worker: capture -> (change detection) -> OCR -> group -> translator -> overlay.
class Pipeline {
public:
    // targetWindow: optional application window to follow. If null, the overlay covers the
    // whole monitor ("full screen" mode).
    Pipeline(const Config& cfg, const RECT& monitorRect, Overlay& overlay, OcrReader& ocr,
             Translator& translator, HWND targetWindow = nullptr);
    ~Pipeline();

    void Start();
    void Stop();
    void ToggleEnabled();
    void ForceRefresh();

private:
    void Run();
    void WaitFor(int ms);
    void Publish(const std::vector<TextBlock>& blocks);

    Config cfg_;
    Overlay& overlay_;
    OcrReader& ocr_;
    Translator& translator_;

    RECT area_{};     // capture area in screen coordinates
    POINT origin_{};  // capture area origin inside the overlay window (overlay coordinates)
    HWND targetHwnd_ = nullptr;   // non-null = follow this app window instead of the monitor
    RECT targetBase_{};           // the followed window's client rect in screen coordinates

    std::thread thread_;
    std::mutex mtx_;
    std::condition_variable cv_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> enabled_{true};
    std::atomic<bool> force_{false};
};
