# Builds dist\LensTL_Setup_<version>.exe with NSIS.
# Usage: powershell -ExecutionPolicy Bypass -File installer\make_installer.ps1 [-Version 1.0.0]
param(
    [string]$Version = '1.0.0',
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$release = Join-Path $repo "build\$Configuration"
$stage = Join-Path $repo 'build\installer_stage'

if (-not (Test-Path (Join-Path $release 'LensTL.exe'))) {
    throw "Release build not found at $release. Build first: cmake --build build --config Release"
}

# --- Find makensis (install via winget if missing) ---
$makensis = $null
$cmd = Get-Command makensis.exe -ErrorAction SilentlyContinue
if ($cmd) { $makensis = $cmd.Source }
if (-not $makensis) {
    foreach ($p in 'C:\Program Files (x86)\NSIS\makensis.exe', 'C:\Program Files\NSIS\makensis.exe') {
        if (Test-Path $p) { $makensis = $p; break }
    }
}
if (-not $makensis) {
    Write-Host 'NSIS not found, installing via winget (NSIS.NSIS)...'
    & winget install --id NSIS.NSIS -e --silent --accept-package-agreements --accept-source-agreements | Out-Null
    foreach ($p in 'C:\Program Files (x86)\NSIS\makensis.exe', 'C:\Program Files\NSIS\makensis.exe') {
        if (Test-Path $p) { $makensis = $p; break }
    }
}
if (-not $makensis) { throw 'makensis.exe not found. Install NSIS (winget install NSIS.NSIS) and retry.' }
Write-Host "Using makensis: $makensis"

# --- Stage the files that go into the installer (no .venv, local config/logs) ---
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Path (Join-Path $stage 'helper') -Force | Out-Null

$rootFiles = 'LensTL.exe', 'LensTL_Launcher.exe', 'install_lensTl.ps1', 'Setup.bat', 'run_lensTL.bat', 'config.example.ini'
foreach ($f in $rootFiles) {
    $src = Join-Path $release $f
    if (-not (Test-Path $src)) { throw "Missing $src" }
    Copy-Item $src (Join-Path $stage $f) -Force
}
Copy-Item (Join-Path $repo 'README.md') (Join-Path $stage 'README.md') -Force
foreach ($f in 'server.py', 'requirements.txt', 'setup_model.py', 'setup_helper.bat') {
    Copy-Item (Join-Path $release "helper\$f") (Join-Path $stage "helper\$f") -Force
}
foreach ($d in 'model', 'tokenizer', 'model-ja', 'tokenizer-ja', 'model-de', 'tokenizer-de', 'model-ru', 'tokenizer-ru', 'whisper-base') {
    $src = Join-Path $release "helper\$d"
    if (-not (Test-Path $src)) { throw "Missing $src (build the helper model first)" }
    Copy-Item $src (Join-Path $stage "helper\$d") -Recurse -Force
}
# Clean default config so the app works immediately (Setup creates it too if missing).
Copy-Item (Join-Path $release 'config.example.ini') (Join-Path $stage 'config.ini') -Force

# --- Build the installer (relative /D paths without spaces; cwd = repo root) ---
$distDir = Join-Path $repo 'dist'
New-Item -ItemType Directory -Path $distDir -Force | Out-Null
$outFull = Join-Path $distDir "LensTL_Setup_$Version.exe"
if (Test-Path $outFull) { Remove-Item $outFull -Force }
# Paths given to makensis are relative to the .nsi directory (installer\).
$outRel = "..\dist\LensTL_Setup_$Version.exe"

Push-Location $repo
try {
    & $makensis "/DVERSION=$Version" '/DSRC_DIR=..\build\installer_stage' "/DOUT_FILE=$outRel" '/DICON_FILE=..\resources\lensTL.ico' (Join-Path $repo 'installer\lensTL_installer.nsi')
    if ($LASTEXITCODE -ne 0) { throw "makensis failed with exit code $LASTEXITCODE" }
} finally {
    Pop-Location
}

Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
$size = [math]::Round((Get-Item $outFull).Length / 1MB, 1)
Write-Host "Installer built: $outFull ($size MB)"
