#include "capture.h"

#include <cstring>

ScreenCapture::~ScreenCapture() {
    if (memDc_) {
        if (oldBitmap_) SelectObject(memDc_, oldBitmap_);
        DeleteDC(memDc_);
    }
    if (dib_) DeleteObject(dib_);
    if (screenDc_) ReleaseDC(nullptr, screenDc_);
}

bool ScreenCapture::Init(const RECT& screenArea) {
    area_ = screenArea;
    w_ = area_.right - area_.left;
    h_ = area_.bottom - area_.top;
    if (w_ <= 0 || h_ <= 0) return false;

    screenDc_ = GetDC(nullptr);
    if (!screenDc_) return false;
    memDc_ = CreateCompatibleDC(screenDc_);
    if (!memDc_) return false;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w_;
    bi.bmiHeader.biHeight = -h_;  // negative = top-down rows
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    dib_ = CreateDIBSection(screenDc_, &bi, DIB_RGB_COLORS, &bits_, nullptr, 0);
    if (!dib_ || !bits_) return false;
    oldBitmap_ = SelectObject(memDc_, dib_);
    return true;
}

bool ScreenCapture::Grab(Frame& out) {
    if (!memDc_ || !bits_) return false;
    if (!BitBlt(memDc_, 0, 0, w_, h_, screenDc_, area_.left, area_.top, SRCCOPY | CAPTUREBLT)) {
        return false;
    }
    out.width = w_;
    out.height = h_;
    out.bgra.resize(static_cast<size_t>(w_) * h_ * 4);
    std::memcpy(out.bgra.data(), bits_, out.bgra.size());
    return true;
}
