# LensTL - Translation text clipping fix (2026-12-18)

## Bug
Friend's screenshots: English translations were cut off horizontally ("Cance", "onfirn", "esolutic",
"Cut single-person frame ratio" clipped, "Synchronize Vertically" clipped). Chinese glyphs are compact; English
translations are wider, but boxes kept the original OCR width and auto-fit only checked height.

Root cause (overlay.cpp Paint): auto font loop picked the largest px where wrapped text HEIGHT fit the box; it
never checked horizontal width, and DrawTextW clipped text wider than the box. Single long words ("Cancel") are
not broken by DT_WORDBREAK, so they were clipped even at small sizes.

## Fix (`src/overlay.cpp` Overlay::Paint)
- New measurement helpers: natural single-line size (`measureNatural`) and wrapped height (`measureWrapped`).
- Auto font mode:
  1. Pick the largest font in [min_font_px, max_font_px] whose single-line natural size fits the ORIGINAL box
     (both width and height).
  2. Otherwise widen the box (up to min(overlayW-16, max(origW, overlayW/3))) using at most the normal font size
     (fontPx, default 20) so small labels don't get huge text; pick largest font that fits single line.
  3. Otherwise smallest font wrapped inside the widened box (height grows).
- Manual font mode: fixed fontPx; if single-line text is wider than the original box, grow the box horizontally
  (up to overlay width - 16) or wrap at full width.
- Expanded box stays centered on the original OCR box and is clamped inside the overlay.
- Full text always drawn inside the final box (DT_WORDBREAK | DT_CENTER); no horizontal/vertical clipping.

## Verified
- Built Release. Test window with small labels (取消, 确认, 确定要退出游戏吗?, 显示模式, 绝对, 其他模式帧率,
  切单人画面比例, 同步垂直) translated and rendered:
  - Auto mode (opacity 85): "Absolutely." ~20px, "Are you sure you want to quit the game?", "Other Mode Frame
    Rates", "Cut individual ratio", "Sync Vertical" all fully visible, boxes sized reasonably.
  - Manual mode (font 20): all translations fully visible in widened boxes.
- Final build (WDA capture exclusion re-enabled): OCR log stays Chinese only (no self-feedback), translations
  produced, process alive; test processes cleaned up.
- Note: this commit also includes the user's pending src refactor changes (comment/style cleanup) that were tested
  in the previous step.
