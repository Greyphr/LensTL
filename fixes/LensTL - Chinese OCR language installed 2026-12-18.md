# LensTL - Chinese OCR language installed (2026-12-18)

## Issue
LensTL exited at startup with:
`Windows OCR does not have language 'zh-Hans-CN' installed. ... Installed OCR languages: en-US`

## Fix (system)
Installed the Windows OCR capability for Chinese (Simplified) using DISM/`Add-WindowsCapability` (elevated):
- `Language.Basic~~~zh-CN~0.0.1.0` - installed
- `Language.OCR~~~zh-CN~0.0.1.0` - installed
- `Language.Fonts.Hans~~~und-HANS~0.0.1.0` - failed (source files not found); not required for OCR

User also added Chinese (Simplified) in Settings > Language & region.

## Verification
- `OcrEngine.AvailableRecognizerLanguages` now returns: `en-US`, `zh-Hans-CN`
- `C:\Windows\OCR` now contains `en-us` and `zh-cn`
- Launched `build\Release\LensTL.exe`: stayed running 5s with no startup error dialog (stopped afterwards for testing)

## Notes for future installs
- New Windows installs need: `Add-WindowsCapability -Online -Name Language.OCR~~~zh-CN~0.0.1.0` (admin), or Settings > add Chinese (Simplified) + Language options > Optical character recognition.
- No code changes were required for this.
