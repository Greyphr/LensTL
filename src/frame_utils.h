#pragma once
#include <algorithm>
#include <cstdlib>

#include "types.h"

// Grayscale samples of a region, taking every `step`-th pixel.
inline std::vector<uint8_t> SampleRegion(const Frame& f, RECT r, int step) {
    std::vector<uint8_t> s;
    r.left = std::max<LONG>(r.left, 0);
    r.top = std::max<LONG>(r.top, 0);
    r.right = std::min<LONG>(r.right, f.width);
    r.bottom = std::min<LONG>(r.bottom, f.height);
    if (r.right <= r.left || r.bottom <= r.top || step < 1) return s;

    s.reserve(static_cast<size_t>((r.right - r.left) / step + 1) *
              static_cast<size_t>((r.bottom - r.top) / step + 1));
    for (LONG y = r.top; y < r.bottom; y += step) {
        const uint8_t* row = f.bgra.data() + static_cast<size_t>(y) * f.width * 4;
        for (LONG x = r.left; x < r.right; x += step) {
            const uint8_t* p = row + static_cast<size_t>(x) * 4;  // B, G, R, A
            s.push_back(static_cast<uint8_t>((p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8));
        }
    }
    return s;
}

// Fraction (0..1) of samples whose brightness differs by more than `tol`.
inline double SigDiff(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int tol = 40) {
    if (a.empty() || a.size() != b.size()) return 1.0;
    size_t changed = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i])) > tol) ++changed;
    }
    return static_cast<double>(changed) / static_cast<double>(a.size());
}

inline bool IsCjk(wchar_t c) {
    return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0xF900 && c <= 0xFAFF);
}

inline int CountCjk(const std::wstring& s) {
    int n = 0;
    for (wchar_t c : s) n += IsCjk(c) ? 1 : 0;
    return n;
}
