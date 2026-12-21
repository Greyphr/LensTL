# LensTL - Launcher tab white-line/overlap fix (2026-12-21)

## Issue
User screenshot (during "Installing requirements..." status) showed a light/grey box/line at the top-left of the
Main tab, even after the dark theme replaced the tab control.

## Cause / fix (launcher/launcher.cpp)
- The status static label (y44..88) overlapped the tab buttons (y78..106) by 10 px. Child controls lacked
  WS_CLIPSIBLINGS / main window lacked WS_CLIPCHILDREN, so a status repaint (e.g. status text changing to
  "Installing requirements...") could repaint over the top of the tab buttons and leave artifacts.
- Added WS_CLIPSIBLINGS to all controls (MakeControl) and WS_CLIPCHILDREN to the launcher window.
- Re-laid out Main/Hotkeys pages so nothing overlaps:
  - status label height 44 -> 38 (y44..82)
  - tab buttons y84..110 (height 26)
  - Main page shifted down 4 px: label 112, combo 130, refresh 129, auto-fit 160, font row 178/184, opacity row
    204/210, language row 236/240, buttons 276..308, subtitles checkbox 320, hint 352..418; client height 428
  - Hotkeys rows start y112; note y258; hint y352.
- Rebuilt LensTL_Launcher.exe; verified screenshot: clean dark tabs, no white strip/box, no overlap.

## Also done
- Updated installed copy in %LOCALAPPDATA%\Programs\LensTL (LensTL_Launcher.exe, LensTL.exe, helper scripts) with the
  fixed build. (The user's earlier Setup/Repair run at 10:50 stopped at "Installing Japanese OCR language..." with no
  installer process left; launcher status stayed "Installing requirements..." - closing/reopening launcher and
  clicking Setup / Repair again resumes from missing items.)
- Note: a stale old launcher instance in the tray would also keep showing the old window (single instance) - close
  it via tray Exit before launching the updated one.
