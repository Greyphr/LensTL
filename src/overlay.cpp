#include "overlay.h"

#include <algorithm>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011  // Windows 10 version 2004+
#endif

namespace {
constexpr wchar_t kClassName[] = L"LensTLOverlay";
constexpr UINT kRefreshMsg = WM_APP + 1;
constexpr UINT kBoundsMsg = WM_APP + 2;
constexpr COLORREF kKeyColor = RGB(255, 0, 255);  // drawn as fully transparent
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

    SetLayeredWindowAttributes(hwnd_, kKeyColor, 0, LWA_COLORKEY);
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

    RECT client;
    GetClientRect(hwnd, &client);
    const int W = client.right, H = client.bottom;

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

    // Double-buffer to avoid flicker.
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    HGDIOBJ stockFont = GetCurrentObject(mem, OBJ_FONT);

    HBRUSH keyBrush = CreateSolidBrush(kKeyColor);
    FillRect(mem, &client, keyBrush);
    DeleteObject(keyBrush);

    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(255, 255, 255));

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

        // Largest font that fits the original box; if even the smallest overflows, grow the box downward.
        HFONT font = nullptr;
        int textH = 0;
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

        if (textH > boxH) box.bottom = box.top + textH;
        if (box.bottom > H) {  // keep on screen
            const int d = box.bottom - H;
            box.top -= d;
            box.bottom -= d;
        }
        const int finalH = box.bottom - box.top;

        FillRect(mem, &box, black);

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
        FillRect(mem, &sb, black);
        SetTextColor(mem, RGB(255, 120, 120));
        RECT st{sb.left + 6, sb.top + 4, sb.right - 6, sb.bottom - 4};
        DrawTextW(mem, status.c_str(), -1, &st, DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(mem, stockFont);
        DeleteObject(sf);
    }

    BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);

    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}
