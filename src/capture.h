#pragma once
#include "types.h"

// Grabs a rectangle of the desktop using GDI BitBlt.
// The overlay window is excluded from capture (WDA_EXCLUDEFROMCAPTURE), so we always
// see the original game pixels, never our own English boxes.
//
// To swap in a faster backend later (DXGI Desktop Duplication or Windows.Graphics.Capture),
// keep this same interface and replace the implementation in capture.cpp.
class ScreenCapture {
public:
    ScreenCapture() = default;
    ~ScreenCapture();
    ScreenCapture(const ScreenCapture&) = delete;
    ScreenCapture& operator=(const ScreenCapture&) = delete;

    bool Init(const RECT& screenArea);  // screen (virtual desktop) coordinates
    bool Grab(Frame& out);

private:
    RECT area_{};
    int w_ = 0, h_ = 0;
    HDC screenDc_ = nullptr;
    HDC memDc_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBitmap_ = nullptr;
    void* bits_ = nullptr;
};
