#include "grouping.h"

#include <algorithm>

namespace {
struct Acc {
    TextBlock block;
    int lastLineHeight = 1;
};
}  // namespace

std::vector<TextBlock> GroupLines(std::vector<OcrLine> lines) {
    std::sort(lines.begin(), lines.end(), [](const OcrLine& a, const OcrLine& b) {
        if (a.rect.top != b.rect.top) return a.rect.top < b.rect.top;
        return a.rect.left < b.rect.left;
    });

    std::vector<Acc> accs;
    for (const auto& ln : lines) {
        const int h = std::max<int>(1, ln.rect.bottom - ln.rect.top);
        const int w = ln.rect.right - ln.rect.left;

        Acc* target = nullptr;
        for (auto it = accs.rbegin(); it != accs.rend(); ++it) {
            Acc& a = *it;
            const double ratio = static_cast<double>(h) / std::max(1, a.lastLineHeight);
            const int gap = ln.rect.top - a.block.rect.bottom;
            const int overlap = std::min(ln.rect.right, a.block.rect.right) -
                                std::max(ln.rect.left, a.block.rect.left);
            const int minW = std::min(w, static_cast<int>(a.block.rect.right - a.block.rect.left));

            const bool similarHeight = ratio >= 0.7 && ratio <= 1.4;
            const bool stacked = gap >= -h / 3 && gap <= static_cast<int>(h * 0.8);
            const bool alignedEnough = overlap > 0 && overlap >= static_cast<int>(0.25 * minW);
            if (similarHeight && stacked && alignedEnough) {
                target = &a;
                break;
            }
        }

        if (target) {
            UnionRect(&target->block.rect, &target->block.rect, &ln.rect);
            target->block.source += ln.text;  // Chinese: no separator needed
            target->lastLineHeight = h;
        } else {
            Acc a;
            a.block.rect = ln.rect;
            a.block.source = ln.text;
            a.lastLineHeight = h;
            accs.push_back(std::move(a));
        }
    }

    std::vector<TextBlock> out;
    out.reserve(accs.size());
    for (auto& a : accs) out.push_back(std::move(a.block));
    return out;
}
