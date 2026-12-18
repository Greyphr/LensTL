#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

struct Frame {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgra;
};

struct OcrLine {
    std::wstring text;
    RECT rect{};
};

struct TextBlock {
    RECT rect{};
    std::wstring source;
    std::wstring translated;
    std::vector<uint8_t> sig;
};
