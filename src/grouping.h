#pragma once
#include <vector>

#include "types.h"

std::vector<TextBlock> GroupLines(std::vector<OcrLine> lines, bool spaced = false);
