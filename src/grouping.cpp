#include "grouping.h"

#include <algorithm>

namespace {
struct Acc {
    TextBlock block;
    int lastHeight = 1;
};
}  // namespace

std::vector<TextBlock> GroupLines(std::vector<OcrLine> lines, bool spaced) {
    std::sort(lines.begin(), lines.end(), [](const OcrLine& a, const OcrLine& b) {
        if (a.rect.top != b.rect.top) return a.rect.top < b.rect.top;
        return a.rect.left < b.rect.left;
    });

    std::vector<Acc> accs;
    for (const auto& ln : lines) {
        int h = std::max<int>(1, ln.rect.bottom - ln.rect.top);
        int w = ln.rect.right - ln.rect.left;

        Acc* target = nullptr;
        for (auto it = accs.rbegin(); it != accs.rend(); ++it) {
            Acc& a = *it;
            double ratio = static_cast<double>(h) / std::max(1, a.lastHeight);
            int gap = ln.rect.top - a.block.rect.bottom;
            int overlap = std::min<int>(ln.rect.right, a.block.rect.right) -
                          std::max<int>(ln.rect.left, a.block.rect.left);
            int minW = std::min<int>(w, a.block.rect.right - a.block.rect.left);

            bool similarHeight = ratio >= 0.7 && ratio <= 1.4;
            bool stacked = gap >= -h / 3 && gap <= h * 0.8;
            bool alignedEnough = overlap > 0 && overlap >= minW / 4;
            if (similarHeight && stacked && alignedEnough) {
                target = &a;
                break;
            }
        }

        if (target) {
            UnionRect(&target->block.rect, &target->block.rect, &ln.rect);
            std::wstring& src = target->block.source;
            if (spaced && !src.empty()) {
                if (src.back() == L'-') src.pop_back();  // word split across two lines
                else src += L' ';
            }
            src += ln.text;
            target->lastHeight = h;
        } else {
            Acc a;
            a.block.rect = ln.rect;
            a.block.source = ln.text;
            a.lastHeight = h;
            accs.push_back(std::move(a));
        }
    }

    std::vector<TextBlock> out;
    out.reserve(accs.size());
    for (auto& a : accs) out.push_back(std::move(a.block));
    return out;
}
