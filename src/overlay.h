#pragma once
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "types.h"

// Transparent, click-through, always-on-top window covering one monitor.
// Draws a solid black box over each text block and the English translation on top.
// Excluded from screen capture so our own output is never read back by OCR.
class Overlay {
public:
    Overlay() = default;
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    bool Create(HINSTANCE inst, const RECT& monitorRect, const Config& cfg, HICON icon = nullptr);

    // Thread-safe. `origin` = where the capture region starts inside the monitor.
    void SetBlocks(std::vector<TextBlock> blocks, POINT origin);
    void SetStatus(const std::wstring& status);  // small error/status line, empty = hidden

    bool ExcludedFromCapture() const { return excluded_; }

private:
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    void Paint(HWND hwnd);

    HWND hwnd_ = nullptr;
    Config cfg_;
    std::mutex mtx_;
    std::vector<TextBlock> blocks_;
    POINT origin_{0, 0};
    std::wstring status_;
    bool excluded_ = false;
};
