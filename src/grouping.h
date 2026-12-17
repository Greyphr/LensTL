#pragma once
#include <vector>

#include "types.h"

// Merges OCR lines that look like one paragraph (similar height, stacked, overlapping horizontally)
// so DeepL gets whole sentences instead of fragments.
std::vector<TextBlock> GroupLines(std::vector<OcrLine> lines);
