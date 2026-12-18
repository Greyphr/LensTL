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
    RECT pendingBounds_{};
    bool hasPendingBounds_ = false;
    bool excluded_ = false;
};
