#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

// One captured screenshot (top-down BGRA, 4 bytes per pixel).
struct Frame {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgra;
};

// One line (or line segment) of text found by OCR. Coordinates are frame-local pixels.
struct OcrLine {
    std::wstring text;
    RECT rect{};
};

// A group of OCR lines treated as one paragraph, plus its translation.
struct TextBlock {
    RECT rect{};                 // frame-local pixels (unpadded)
    std::wstring source;         // Chinese text
    std::wstring translated;     // English text
    std::vector<uint8_t> sig;    // grayscale thumbnail of the region, used to detect "text changed"
};
