#include "overlay.h"

#include <algorithm>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011  // Windows 10 version 2004+
#endif

namespace {
constexpr wchar_t kClassName[] = L"LensTLOverlay";
constexpr UINT kRefreshMsg = WM_APP + 1;
constexpr UINT kBoundsMsg = WM_APP + 2;
constexpr UINT_PTR kTopmostTimer = 1;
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
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&wc)) return false;

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kClassName, L"LensTL Overlay", WS_POPUP,
        mon.left, mon.top, mon.right - mon.left, mon.bottom - mon.top,
        nullptr, nullptr, inst, this);
    if (!hwnd_) return false;

    if (icon) {
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }

    // The window is painted with per-pixel alpha (UpdateLayeredWindow in Paint), so the black
    // boxes can be translucent and the rest of the window fully transparent.
    excluded_ = SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) != FALSE;

    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetTimer(hwnd_, kTopmostTimer, 1000, nullptr);  // keep ourselves above the game
    return true;
}

void Overlay::SetBlocks(std::vector<TextBlock> blocks, POINT origin) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        blocks_ = std::move(blocks);
        origin_ = origin;
    }
    if (hwnd_) PostMessageW(hwnd_, kRefreshMsg, 0, 0);
}

void Overlay::SetStatus(const std::wstring& status) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (status_ == status) return;
        status_ = status;
    }
    if (hwnd_) PostMessageW(hwnd_, kRefreshMsg, 0, 0);
}

void Overlay::SetBounds(const RECT& screenRect) {
    if (screenRect.right <= screenRect.left || screenRect.bottom <= screenRect.top) return;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        pendingBounds_ = screenRect;
        hasPendingBounds_ = true;
    }
    if (hwnd_) PostMessageW(hwnd_, kBoundsMsg, 0, 0);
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
        case kRefreshMsg:
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case kBoundsMsg:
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
            if (w == kTopmostTimer) {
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
    const int W = client.right, H = client.bottom;
    if (W <= 0 || H <= 0) {
        EndPaint(hwnd, &ps);
        return;
    }

    // Snapshot shared state.
    std::vector<TextBlock> blocks;
    POINT origin;
    std::wstring status;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        blocks = blocks_;
        origin = origin_;
        status = status_;
    }

    // 32-bpp top-down DIB. We draw the boxes/text on pure black (white text = luminance gives
    // the text coverage), then bake per-pixel alpha in place and hand it to UpdateLayeredWindow.
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;  // top-down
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
    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    FillRect(mem, &full, black);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(255, 255, 255));

    // mask = pixels covered by a translation box / status box (where the translucent black goes).
    std::vector<uint8_t> mask(static_cast<size_t>(W) * H, 0);
    auto markBox = [&](const RECT& b) {
        const int l = std::clamp<int>(b.left, 0, W);
        const int t = std::clamp<int>(b.top, 0, H);
        const int r = std::clamp<int>(b.right, 0, W);
        const int bo = std::clamp<int>(b.bottom, 0, H);
        if (r <= l) return;
        for (int y = t; y < bo; ++y) {
            std::fill_n(&mask[static_cast<size_t>(y) * W + l], r - l, static_cast<uint8_t>(1));
        }
    };

    auto makeFont = [&](int px) {
        return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, cfg_.fontName.c_str());
    };

    for (const auto& b : blocks) {
        if (b.translated.empty()) continue;

        RECT box = b.rect;
        OffsetRect(&box, origin.x, origin.y);
        InflateRect(&box, cfg_.paddingPx, cfg_.paddingPx);
        const int boxW = std::max<int>(1, box.right - box.left);
        const int boxH = box.bottom - box.top;

        HFONT font = nullptr;
        int textH = 0;
        if (cfg_.autoFontSize) {
            // Auto size: largest font that fits the original box; if even the smallest
            // overflows, grow the box downward.
            for (int px = cfg_.maxFontPx; px >= cfg_.minFontPx; --px) {
                font = makeFont(px);
                SelectObject(mem, font);
                RECT calc{0, 0, boxW, 0};
                DrawTextW(mem, b.translated.c_str(), -1, &calc,
                          DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
                textH = calc.bottom - calc.top;
                if (textH <= boxH || px == cfg_.minFontPx) break;
                SelectObject(mem, stockFont);
                DeleteObject(font);
                font = nullptr;
            }
        } else {
            // Manual size: use the fixed font size; the box grows if the text needs more room.
            const int px = std::clamp(cfg_.fontPx, 6, 96);
            font = makeFont(px);
            SelectObject(mem, font);
            RECT calc{0, 0, boxW, 0};
            DrawTextW(mem, b.translated.c_str(), -1, &calc,
                      DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
            textH = calc.bottom - calc.top;
        }

        if (textH > boxH) box.bottom = box.top + textH;
        if (box.bottom > H) {  // keep on screen
            const int d = box.bottom - H;
            box.top -= d;
            box.bottom -= d;
        }
        const int finalH = box.bottom - box.top;

        markBox(box);

        RECT tr = box;
        tr.top += (finalH - textH) / 2;
        tr.bottom = tr.top + textH;
        DrawTextW(mem, b.translated.c_str(), -1, &tr, DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);

        SelectObject(mem, stockFont);
        if (font) DeleteObject(font);
    }

    // Small status/error line in the top-left corner.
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

    // Bake premultiplied per-pixel alpha:
    //   outside boxes -> alpha 0 (transparent, clicks pass through anyway)
    //   inside boxes  -> black at bgOpacity, blended with white/red antialiased text on top.
    const int boxAlpha = (std::clamp(cfg_.bgOpacityPct, 0, 100) * 255 + 50) / 100;
    uint8_t* px = static_cast<uint8_t*>(bits);
    const size_t n = static_cast<size_t>(W) * H;
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = px + i * 4;  // B, G, R, A
        if (!mask[i]) {
            p[0] = p[1] = p[2] = p[3] = 0;
            continue;
        }
        const unsigned m = std::max({p[0], p[1], p[2]});
        unsigned a = static_cast<unsigned>(boxAlpha) + ((255u - static_cast<unsigned>(boxAlpha)) * m) / 255u;
        p[3] = static_cast<uint8_t>(std::min<unsigned>(a, 255u));
        // RGB stays as drawn on black = already premultiplied (color * coverage).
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
