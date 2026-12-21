#pragma once
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "types.h"

class Overlay {
public:
    Overlay() = default;
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    bool Create(HINSTANCE inst, const RECT& monitorRect, const Config& cfg, HICON icon = nullptr);

    void SetBlocks(std::vector<TextBlock> blocks, POINT origin);
    void SetStatus(const std::wstring& status);
    void SetBounds(const RECT& screenRect);
    // Auto-generated subtitle line drawn bottom-center (empty = hidden).
    void SetSubtitle(const std::wstring& text);

    // Thread-safe. True when the overlay is kept out of captures by briefly hiding it during each
    // screen grab (older Windows without WDA_EXCLUDEFROMCAPTURE). Call SetCaptureVisibility(false)
    // before grabbing the screen and SetCaptureVisibility(true) right after.
    bool LegacyHideCapture() const { return legacyHide_; }
    void SetCaptureVisibility(bool visible);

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
    std::wstring subtitle_;
    RECT pendingBounds_{};
    bool hasPendingBounds_ = false;
    bool excluded_ = false;
    bool legacyHide_ = false;
};
