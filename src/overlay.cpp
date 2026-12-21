#include "overlay.h"

#include <algorithm>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011  // Windows 10 version 2004+
#endif

namespace {
constexpr wchar_t CLASS_NAME[] = L"LensTLOverlay";
constexpr UINT REFRESH_MSG = WM_APP + 1;
constexpr UINT BOUNDS_MSG = WM_APP + 2;
constexpr UINT CAPTURE_VISIBILITY_MSG = WM_APP + 3;
constexpr UINT_PTR TOPMOST_TIMER = 1;
}  // namespace

Overlay::~Overlay() {
    if (hwnd_) DestroyWindow(hwnd_);
}

bool Overlay::Create(HINSTANCE inst, const RECT& mon, const Config& cfg, HICON icon) {
    cfg_ = cfg;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &Overlay::WndProc;
    wc.hInstance = inst;
    wc.hIcon = icon;
    wc.hIconSm = icon;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&wc)) return false;

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        CLASS_NAME, L"LensTL Overlay", WS_POPUP,
        mon.left, mon.top, mon.right - mon.left, mon.bottom - mon.top,
        nullptr, nullptr, inst, this);
    if (!hwnd_) return false;

    if (icon) {
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }

    // Windows 10 2004+ hides the overlay from captures with WDA_EXCLUDEFROMCAPTURE, so screen grabs
    // see the original pixels underneath. Older Windows 10 builds don't support that flag; there
    // the pipeline hides the overlay just for the duration of each grab instead (DwmFlush + BitBlt),
    // then shows it again. LENSTL_LEGACY_CAPTURE=1 forces that fallback (also handy for testing).
    wchar_t envBuf[8] = {};
    const bool forceLegacy = GetEnvironmentVariableW(L"LENSTL_LEGACY_CAPTURE", envBuf, 8) > 0 && envBuf[0] != L'0';
    if (forceLegacy) {
        legacyHide_ = true;
        excluded_ = true;
    } else {
        excluded_ = SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) != FALSE;
        if (!excluded_) {
            legacyHide_ = true;
            excluded_ = true;
        }
    }

    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetTimer(hwnd_, TOPMOST_TIMER, 1000, nullptr);
    return true;
}

void Overlay::SetBlocks(std::vector<TextBlock> blocks, POINT origin) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        blocks_ = std::move(blocks);
        origin_ = origin;
    }
    if (hwnd_) PostMessageW(hwnd_, REFRESH_MSG, 0, 0);
}

void Overlay::SetStatus(const std::wstring& status) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (status_ == status) return;
        status_ = status;
    }
    if (hwnd_) PostMessageW(hwnd_, REFRESH_MSG, 0, 0);
}

void Overlay::SetSubtitle(const std::wstring& text) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (subtitle_ == text) return;
        subtitle_ = text;
    }
    if (hwnd_) PostMessageW(hwnd_, REFRESH_MSG, 0, 0);
}

void Overlay::SetBounds(const RECT& screenRect) {
    if (screenRect.right <= screenRect.left || screenRect.bottom <= screenRect.top) return;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        pendingBounds_ = screenRect;
        hasPendingBounds_ = true;
    }
    if (hwnd_) PostMessageW(hwnd_, BOUNDS_MSG, 0, 0);
}

void Overlay::SetCaptureVisibility(bool visible) {
    if (!legacyHide_ || !hwnd_) return;
    SendMessageW(hwnd_, CAPTURE_VISIBILITY_MSG, visible ? 0 : 1, 0);
}

LRESULT CALLBACK Overlay::WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Overlay* self = nullptr;
    if (m == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(l);
        self = static_cast<Overlay*>(cs->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<Overlay*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    }

    switch (m) {
        case WM_ERASEBKGND:
            return 1;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case REFRESH_MSG:
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case CAPTURE_VISIBILITY_MSG:
            if (self && self->legacyHide_) {
                SetWindowPos(h, nullptr, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                                 (w ? SWP_HIDEWINDOW : SWP_SHOWWINDOW));
            }
            return 0;
        case BOUNDS_MSG:
            if (self) {
                RECT r{};
                bool has = false;
                {
                    std::lock_guard<std::mutex> lk(self->mtx_);
                    r = self->pendingBounds_;
                    has = self->hasPendingBounds_;
                    self->hasPendingBounds_ = false;
                }
                if (has) {
                    SetWindowPos(h, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                                 SWP_NOACTIVATE);
                    InvalidateRect(h, nullptr, FALSE);
                }
            }
            return 0;
        case WM_TIMER:
            if (w == TOPMOST_TIMER) {
                SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            return 0;
        case WM_PAINT:
            if (self) {
                self->Paint(h);
            } else {
                PAINTSTRUCT ps;
                BeginPaint(h, &ps);
                EndPaint(h, &ps);
            }
            return 0;
        default:
            break;
    }
    return DefWindowProcW(h, m, w, l);
}

void Overlay::Paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    (void)hdc;

    RECT client;
    GetClientRect(hwnd, &client);
    int W = client.right, H = client.bottom;
    if (W <= 0 || H <= 0) {
        EndPaint(hwnd, &ps);
        return;
    }

    std::vector<TextBlock> blocks;
    POINT origin;
    std::wstring status;
    std::wstring subtitle;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        blocks = blocks_;
        origin = origin_;
        status = status_;
        subtitle = subtitle_;
    }

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!mem || !dib || !bits) {
        if (dib) DeleteObject(dib);
        if (mem) DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return;
    }
    HGDIOBJ oldBmp = SelectObject(mem, dib);
    HGDIOBJ stockFont = GetCurrentObject(mem, OBJ_FONT);

    RECT full{0, 0, W, H};
    FillRect(mem, &full, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(255, 255, 255));

    std::vector<uint8_t> mask(static_cast<size_t>(W) * H, 0);
    auto markBox = [&](const RECT& b) {
        int l = std::clamp<int>(b.left, 0, W);
        int t = std::clamp<int>(b.top, 0, H);
        int r = std::clamp<int>(b.right, 0, W);
        int bo = std::clamp<int>(b.bottom, 0, H);
        if (r <= l) return;
        for (int y = t; y < bo; ++y) {
            std::fill_n(&mask[static_cast<size_t>(y) * W + l], r - l, 1);
        }
    };

    auto makeFont = [&](int px) {
        return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, cfg_.fontName.c_str());
    };

    // Natural single-line size of `text` at font size `px`.
    auto measureNatural = [&](const std::wstring& text, int px) -> SIZE {
        HFONT f = makeFont(px);
        HGDIOBJ old = SelectObject(mem, f);
        RECT c{0, 0, 0, 0};
        DrawTextW(mem, text.c_str(), -1, &c, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, old);
        DeleteObject(f);
        return SIZE{c.right - c.left, c.bottom - c.top};
    };
    // Height of `text` at font size `px` when wrapped to `wrapW` pixels.
    auto measureWrapped = [&](const std::wstring& text, int px, int wrapW) -> int {
        HFONT f = makeFont(px);
        HGDIOBJ old = SelectObject(mem, f);
        RECT c{0, 0, wrapW, 0};
        DrawTextW(mem, text.c_str(), -1, &c, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(mem, old);
        DeleteObject(f);
        return c.bottom - c.top;
    };

    const int maxBoxW = std::max<int>(1, W - 16);  // expanded boxes stay inside the overlay

    for (const auto& b : blocks) {
        if (b.translated.empty()) continue;

        RECT box = b.rect;
        OffsetRect(&box, origin.x, origin.y);
        InflateRect(&box, cfg_.paddingPx, cfg_.paddingPx);
        const int origW = std::max<int>(1, box.right - box.left);
        const int origH = std::max<int>(1, box.bottom - box.top);

        // Choose a font size and box size so the WHOLE translation is visible (English text is
        // usually wider than the original Chinese, so the box may need to grow or the font shrink).
        int fontPx = cfg_.autoFontSize ? cfg_.minFontPx : std::clamp<int>(cfg_.fontPx, 6, 96);
        int finalW = origW;
        int textH = origH;

        if (cfg_.autoFontSize) {
            bool found = false;
            // 1) Largest font that fits the original box on a single line.
            for (int px = cfg_.maxFontPx; px >= cfg_.minFontPx; --px) {
                SIZE nat = measureNatural(b.translated, px);
                if (nat.cx <= origW && nat.cy <= origH) {
                    fontPx = px;
                    finalW = origW;
                    textH = nat.cy;
                    found = true;
                    break;
                }
            }
            if (!found) {
                // 2) Grow the box horizontally (up to ~1/3 of the overlay width). Use at most the
                //    normal font size (fontPx) so tiny original labels don't get a huge box.
                const int limitW = std::min<int>(maxBoxW, std::max<int>(origW, W / 3));
                const int expandMaxPx = std::clamp<int>(cfg_.fontPx, cfg_.minFontPx, cfg_.maxFontPx);
                for (int px = expandMaxPx; px >= cfg_.minFontPx; --px) {
                    SIZE nat = measureNatural(b.translated, px);
                    if (nat.cx <= limitW) {
                        fontPx = px;
                        finalW = std::min<int>(maxBoxW, std::max<int>(origW, nat.cx + 2));
                        textH = nat.cy;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    // 3) Smallest font, wrapped inside the widened box.
                    fontPx = cfg_.minFontPx;
                    finalW = limitW;
                    textH = measureWrapped(b.translated, fontPx, finalW);
                }
            }
        } else {
            SIZE nat = measureNatural(b.translated, fontPx);
            if (nat.cx <= origW) {
                finalW = origW;
                textH = nat.cy;
            } else if (nat.cx + 2 <= maxBoxW) {
                finalW = nat.cx + 2;
                textH = nat.cy;
            } else {
                finalW = maxBoxW;
                textH = measureWrapped(b.translated, fontPx, finalW);
            }
        }

        int finalH = std::max<int>(origH, textH);
        finalW = std::min<int>(finalW, W);
        finalH = std::min<int>(finalH, H);

        // Keep the box centered on the original OCR area, clamped inside the overlay.
        const int cx = box.left + origW / 2;
        const int cy = box.top + origH / 2;
        const int left = std::clamp<int>(cx - finalW / 2, 0, std::max<int>(0, W - finalW));
        const int top = std::clamp<int>(cy - finalH / 2, 0, std::max<int>(0, H - finalH));
        RECT drawBox{left, top, left + finalW, top + finalH};
        markBox(drawBox);

        HFONT font = makeFont(fontPx);
        SelectObject(mem, font);
        RECT tr = drawBox;
        tr.top += (finalH - textH) / 2;
        tr.bottom = tr.top + textH;
        DrawTextW(mem, b.translated.c_str(), -1, &tr, DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
        SelectObject(mem, stockFont);
        DeleteObject(font);
    }

    if (!status.empty()) {
        HFONT sf = makeFont(16);
        SelectObject(mem, sf);
        RECT calc{0, 0, 600, 0};
        DrawTextW(mem, status.c_str(), -1, &calc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        RECT sb{8, 8, 8 + (calc.right - calc.left) + 12, 8 + (calc.bottom - calc.top) + 8};
        markBox(sb);
        SetTextColor(mem, RGB(255, 120, 120));
        RECT st{sb.left + 6, sb.top + 4, sb.right - 6, sb.bottom - 4};
        DrawTextW(mem, status.c_str(), -1, &st, DT_WORDBREAK | DT_NOPREFIX);
        SetTextColor(mem, RGB(255, 255, 255));
        SelectObject(mem, stockFont);
        DeleteObject(sf);
    }

    // Auto-generated subtitle: bottom-center box, wrapped if needed.
    if (!subtitle.empty()) {
        const int maxW = std::max<int>(120, W - 64);
        HFONT sf = makeFont(26);
        SelectObject(mem, sf);
        RECT calc{0, 0, 0, 0};
        DrawTextW(mem, subtitle.c_str(), -1, &calc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        int tw = calc.right - calc.left;
        int th = calc.bottom - calc.top;
        if (tw > maxW) {
            RECT c2{0, 0, maxW, 0};
            DrawTextW(mem, subtitle.c_str(), -1, &c2, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            th = c2.bottom - c2.top;
            tw = maxW;
        }
        const int padX = 14, padY = 10;
        const int bw = std::min<int>(W - 8, tw + padX * 2);
        const int bh = th + padY * 2;
        const int bx = std::max<int>(0, (W - bw) / 2);
        const int by = std::max<int>(0, H - bh - 36);
        RECT sb{bx, by, bx + bw, by + bh};
        markBox(sb);
        RECT tr{bx + padX, by + padY, bx + padX + tw, by + padY + th};
        SetTextColor(mem, RGB(255, 255, 255));
        DrawTextW(mem, subtitle.c_str(), -1, &tr, DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
        SelectObject(mem, stockFont);
        DeleteObject(sf);
    }

    int boxAlpha = (std::clamp(cfg_.bgOpacityPct, 0, 100) * 255 + 50) / 100;
    uint8_t* px = static_cast<uint8_t*>(bits);
    size_t n = static_cast<size_t>(W) * H;
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = px + i * 4;
        if (!mask[i]) {
            p[0] = p[1] = p[2] = p[3] = 0;
            continue;
        }
        unsigned m = std::max({p[0], p[1], p[2]});
        unsigned a = static_cast<unsigned>(boxAlpha) + ((255u - boxAlpha) * m) / 255u;
        p[3] = static_cast<uint8_t>(std::min(a, 255u));
    }

    RECT wr{};
    GetWindowRect(hwnd, &wr);
    POINT dst{wr.left, wr.top};
    POINT src{0, 0};
    SIZE size{W, H};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, nullptr, &dst, &size, mem, &src, 0, &blend, ULW_ALPHA);

    SelectObject(mem, oldBmp);
    DeleteObject(dib);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}
