# LensTL dependency checker / installer.
# Run from the folder containing LensTL.exe (Setup.bat does this for you).
# It checks and installs everything LensTL needs on a fresh Windows PC:
#   1. Chinese (Simplified) Windows OCR language capability  (needs admin + internet)
#   2. Microsoft Visual C++ 2015-2022 x64 runtime            (needs admin + internet)
#   3. Python + helper virtual environment + pip packages    (per-user, internet)
#   4. Offline translation model + tokenizer                 (internet once)
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File install_lensTl.ps1             (check + install, self-elevates)
#   powershell -ExecutionPolicy Bypass -File install_lensTl.ps1 -CheckOnly  (only report what is missing)
#   powershell -ExecutionPolicy Bypass -File install_lensTl.ps1 -NoElevate  (do not try to elevate)

param(
    [switch]$CheckOnly,
    [switch]$NoElevate
)

$ErrorActionPreference = 'Stop'
$AppDir = if ($PSScriptRoot) { $PSScriptRoot } else { Split-Path -Parent $MyInvocation.MyCommand.Path }
$HelperDir = Join-Path $AppDir 'helper'
$VenvDir = Join-Path $HelperDir '.venv'
$VenvPy = Join-Path $VenvDir 'Scripts\python.exe'
$LogPath = Join-Path $AppDir 'install_log.txt'

function Log($msg, $color = 'Gray') {
    Write-Host $msg -ForegroundColor $color
    if (-not $CheckOnly) {
        try { Add-Content -Path $LogPath -Value ("[{0}] {1}" -f (Get-Date -Format 'HH:mm:ss'), $msg) -Encoding UTF8 } catch {}
    }
}

function Test-Admin {
    try {
        $id = [Security.Principal.WindowsIdentity]::GetCurrent()
        $p = New-Object Security.Principal.WindowsPrincipal($id)
        return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    } catch { return $false }
}

function Test-OcrInstalled {
    foreach ($d in 'zh-cn', 'zh-hans-cn') {
        if (Test-Path (Join-Path $env:WINDIR "OCR\$d")) { return $true }
    }
    return $false
}

# Extra game languages: Windows capability tag and the folder names under Windows\OCR.
$ExtraOcr = @(
    @{ Name = 'Japanese'; Tag = 'ja-JP'; Dirs = 'ja', 'ja-jp' },
    @{ Name = 'German';   Tag = 'de-DE'; Dirs = 'de-de', 'de' },
    @{ Name = 'Russian';  Tag = 'ru-RU'; Dirs = 'ru', 'ru-ru' }
)

function Test-ExtraOcr($lang) {
    foreach ($d in $lang.Dirs) {
        if (Test-Path (Join-Path $env:WINDIR "OCR\$d")) { return $true }
    }
    return $false
}

function Test-ExtraModels {
    foreach ($s in 'ja', 'de', 'ru') {
        if (-not (Test-Path (Join-Path $HelperDir "model-$s\model.bin"))) { return $false }
        if (-not (Test-Path (Join-Path $HelperDir "tokenizer-$s\tokenizer_config.json"))) { return $false }
    }
    return $true
}

function Test-SubtitleModel {
    return (Test-Path (Join-Path $HelperDir 'whisper-base\model.bin'))
}

function Test-SubtitleDeps {
    $sp = Join-Path $VenvDir 'Lib\site-packages'
    return ((Test-Path (Join-Path $sp 'faster_whisper')) -and (Test-Path (Join-Path $sp 'soundcard')))
}

function Test-VcRuntime {
    foreach ($f in 'vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll') {
        if (-not (Test-Path (Join-Path $env:WINDIR "System32\$f"))) { return $false }
    }
    return $true
}

function Get-VenvBaseHome {
    $cfg = Join-Path $VenvDir 'pyvenv.cfg'
    if (-not (Test-Path $cfg)) { return $null }
    foreach ($line in Get-Content $cfg) {
        if ($line -match '^\s*home\s*=\s*(.+)$') { return $Matches[1].Trim() }
    }
    return $null
}

function Test-HelperPackages {
    $sp = Join-Path $VenvDir 'Lib\site-packages'
    foreach ($m in 'ctranslate2', 'transformers', 'torch', 'sentencepiece') {
        if (-not ((Test-Path (Join-Path $sp $m)) -or (Test-Path (Join-Path $sp "$m.py")))) { return $false }
    }
    if (-not (Test-Path (Join-Path $HelperDir 'model'))) { return $false }
    if (-not (Test-Path (Join-Path $HelperDir 'tokenizer'))) { return $false }
    return $true
}

function Test-HelperEnv {
    if (-not (Test-Path $VenvPy)) { return $false }
    $base = Get-VenvBaseHome
    if (-not $base) { return $false }
    if (-not (Test-Path (Join-Path $base 'python.exe'))) { return $false }
    return Test-HelperPackages
}

function Find-SystemPython {
    $cands = @()
    $py = Get-Command py.exe -ErrorAction SilentlyContinue
    if ($py) {
        try {
            $p = & py -3 -c "import sys;print(sys.executable)" 2>$null
            if ($LASTEXITCODE -eq 0 -and $p) { $cands += $p.Trim() }
        } catch {}
    }
    foreach ($c in (Get-Command python.exe -All -ErrorAction SilentlyContinue)) {
        if ($c.Source -and ($c.Source -notmatch 'WindowsApps')) { $cands += $c.Source }
    }
    foreach ($d in @((Join-Path $env:LOCALAPPDATA 'Programs\Python'), (Join-Path $env:LOCALAPPDATA 'Python'))) {
        foreach ($sub in (Get-ChildItem $d -Directory -ErrorAction SilentlyContinue)) {
            $exe = Join-Path $sub.FullName 'python.exe'
            if (Test-Path $exe) { $cands += $exe }
        }
    }
    foreach ($c in ($cands | Select-Object -Unique)) {
        try {
            $v = & $c -c "import sys;print('%d.%d' % sys.version_info[:2])" 2>$null
            if ($LASTEXITCODE -eq 0 -and $v -match '^3\.(9|1[0-9])$') { return $c }
        } catch {}
    }
    return $null
}

function Install-Python {
    Log 'Python 3 was not found. Installing Python...' Yellow
    $winget = Get-Command winget.exe -ErrorAction SilentlyContinue
    if ($winget) {
        Log 'Trying winget (Python.Python.3.12)...'
        try {
            & winget install --id Python.Python.3.12 -e --scope user --silent --accept-package-agreements --accept-source-agreements 2>&1 |
                ForEach-Object { Log "  $_" DarkGray }
        } catch { Log "  winget failed: $($_.Exception.Message)" Yellow }
        $p = Find-SystemPython
        if ($p) { return $p }
    }
    foreach ($ver in '3.12.10', '3.12.9', '3.12.8', '3.12.7') {
        $exe = Join-Path $env:TEMP "python-$ver-amd64.exe"
        try {
            Log "Downloading Python $ver from python.org..."
            Invoke-WebRequest -Uri "https://www.python.org/ftp/python/$ver/python-$ver-amd64.exe" -OutFile $exe -UseBasicParsing
            Log "Installing Python $ver (silent, per-user)..."
            $p = Start-Process -FilePath $exe -ArgumentList '/quiet', 'InstallAllUsers=0', 'PrependPath=1', 'Include_test=0', 'Include_launcher=1' -Wait -PassThru
            Log "Python installer exit code: $($p.ExitCode)"
            $found = Find-SystemPython
            if ($found) { return $found }
        } catch { Log "  Python $ver failed: $($_.Exception.Message)" Yellow }
    }
    return $null
}

function Install-Ocr {
    Log 'Installing Chinese (Simplified) OCR language capability (needs internet / Windows Update)...' Yellow
    foreach ($cap in 'Language.Basic~~~zh-CN~0.0.1.0', 'Language.OCR~~~zh-CN~0.0.1.0') {
        Log "  Add-WindowsCapability $cap"
        try {
            $r = Add-WindowsCapability -Online -Name $cap -ErrorAction Stop
            Log "  done (restartNeeded=$($r.RestartNeeded))"
        } catch {
            Log "  WARNING: $($_.Exception.Message)" Yellow
        }
    }
}

function Install-VcRuntime {
    $exe = Join-Path $env:TEMP 'vc_redist.x64.exe'
    Log 'Downloading Microsoft Visual C++ 2015-2022 Redistributable (x64)...' Yellow
    Invoke-WebRequest -Uri 'https://aka.ms/vs/17/release/vc_redist.x64.exe' -OutFile $exe -UseBasicParsing
    Log 'Installing VC++ runtime (silent)...'
    $p = Start-Process -FilePath $exe -ArgumentList '/install', '/quiet', '/norestart' -Wait -PassThru
    Log "VC++ runtime installer exit code: $($p.ExitCode)"
    if ($p.ExitCode -notin 0, 1638, 3010) { Log 'WARNING: VC++ runtime installer returned an error code.' Yellow }
}

function Install-HelperEnv($pyExe) {
    if (Test-Path $VenvDir) {
        Log 'Removing old/broken helper environment...'
        Remove-Item -Recurse -Force $VenvDir
    }
    Log "Creating Python environment (helper\.venv) using $pyExe ..."
    & $pyExe -m venv $VenvDir
    if ($LASTEXITCODE -ne 0) { throw 'Failed to create the virtual environment.' }

    Log 'Installing Python packages (ctranslate2, transformers, sentencepiece, torch). This downloads a few hundred MB...'
    & $VenvPy -m pip install --upgrade pip
    & $VenvPy -m pip install -r (Join-Path $HelperDir 'requirements.txt')
    if ($LASTEXITCODE -ne 0) { throw 'pip install failed.' }

    if (-not (Test-Path (Join-Path $HelperDir 'model')) -or -not (Test-Path (Join-Path $HelperDir 'tokenizer'))) {
        Log 'Downloading and converting the offline translation model (one-time, needs internet)...'
        Push-Location $HelperDir
        try {
            & $VenvPy (Join-Path $HelperDir 'setup_model.py')
            if ($LASTEXITCODE -ne 0) { throw 'Model setup failed.' }
        } finally { Pop-Location }
    }
}

# ---------------------------------------------------------------- CheckOnly
if ($CheckOnly) {
    $missing = 0
    function Report($ok, $name, $hint) {
        if ($ok) { Write-Host "[OK]      $name" -ForegroundColor Green }
        else { Write-Host "[MISSING] $name  ($hint)" -ForegroundColor Yellow; $script:missing++ }
    }
    Report (Test-OcrInstalled) 'Chinese (Simplified) Windows OCR language' 'needs admin: Add-WindowsCapability Language.OCR~~~zh-CN'
    foreach ($l in $ExtraOcr) { Report (Test-ExtraOcr $l) "$($l.Name) Windows OCR language" 'run Setup' }
    Report (Test-ExtraModels) 'Japanese, German and Russian models' 'setup_model.py'
    Report (Test-SubtitleDeps) 'Auto subtitle packages (faster-whisper, soundcard)' 'pip install requirements.txt'
    Report (Test-SubtitleModel) 'Auto subtitle Whisper model' 'setup_model.py'
    Report (Test-VcRuntime) 'Microsoft Visual C++ runtime (x64)' 'vc_redist.x64.exe'
    Report (Test-HelperEnv) 'Offline helper (Python venv + packages + model)' 'Python + pip requirements + setup_model.py'
    Report ((Test-Path (Join-Path $AppDir 'LensTL.exe')) -and (Test-Path (Join-Path $HelperDir 'server.py'))) 'LensTL program files' 'run from the extracted LensTL folder'
    if ($missing -eq 0) { Write-Host 'All requirements are installed.' -ForegroundColor Green; exit 0 }
    Write-Host "$missing requirement(s) missing. Run Setup.bat or click Setup/Repair in the launcher." -ForegroundColor Yellow
    exit 1
}

# ---------------------------------------------------------------- Elevation
if (-not (Test-Admin) -and -not $NoElevate) {
    Write-Host 'Requesting administrator rights (needed for the Chinese OCR language and VC++ runtime)...'
    $args2 = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"")
    try {
        $p = Start-Process -FilePath 'powershell.exe' -Verb RunAs -ArgumentList $args2 -Wait -PassThru
        exit $p.ExitCode
    } catch {
        Write-Host "Administrator rights were not granted: $($_.Exception.Message)" -ForegroundColor Red
        Write-Host 'OCR language / VC++ runtime cannot be installed without admin. You can still try the rest with -NoElevate.'
        exit 1
    }
}

# ---------------------------------------------------------------- Install
try { Remove-Item $LogPath -Force -ErrorAction SilentlyContinue } catch {}
Log "=== LensTL setup started $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') ===" Cyan
Log "App folder: $AppDir"
Log "Administrator: $(Test-Admin)"

if (-not (Test-Path (Join-Path $AppDir 'LensTL.exe')) -or -not (Test-Path (Join-Path $HelperDir 'server.py'))) {
    Log "ERROR: LensTL.exe / helper\server.py not found next to this script. Run setup from the LensTL folder." Red
    exit 1
}
$cfg = Join-Path $AppDir 'config.ini'
$cfgEx = Join-Path $AppDir 'config.example.ini'
if (-not (Test-Path $cfg) -and (Test-Path $cfgEx)) {
    Copy-Item $cfgEx $cfg
    Log 'Created config.ini from config.example.ini'
}

$failed = $false

# 1. Chinese OCR
if (Test-OcrInstalled) {
    Log 'OCR: Chinese (Simplified) OCR language is already installed.' Green
} else {
    Install-Ocr
    if (Test-OcrInstalled) { Log 'OCR: installed OK.' Green }
    else { Log 'OCR: FAILED to install. Check internet / Windows Update and try again.' Red; $failed = $true }
}

foreach ($l in $ExtraOcr) {
    if (Test-ExtraOcr $l) { Log "OCR: $($l.Name) is already installed." Green; continue }
    Log "Installing $($l.Name) OCR language..." Yellow
    foreach ($cap in "Language.Basic~~~$($l.Tag)~0.0.1.0", "Language.OCR~~~$($l.Tag)~0.0.1.0") {
        try { Add-WindowsCapability -Online -Name $cap -ErrorAction Stop | Out-Null }
        catch { Log "  WARNING: $($_.Exception.Message)" Yellow }
    }
    if (-not (Test-ExtraOcr $l)) { Log "OCR: $($l.Name) could not be confirmed. Run Setup again or restart Windows." Yellow }
}

# 2. VC++ runtime
if (Test-VcRuntime) {
    Log 'VC++ runtime: already installed.' Green
} else {
    try {
        Install-VcRuntime
        if (Test-VcRuntime) { Log 'VC++ runtime: installed OK.' Green }
        else { Log 'VC++ runtime: still missing. A reboot may be required.' Yellow }
    } catch { Log "VC++ runtime: FAILED - $($_.Exception.Message)" Red; $failed = $true }
}

# 3. Helper environment (Python + packages + model)
$helperOk = Test-HelperEnv
if ($helperOk) {
    # Verify the packages actually import in case files are partially broken.
    try {
        & $VenvPy -c "import ctranslate2, transformers, sentencepiece, torch" 2>$null
        if ($LASTEXITCODE -ne 0) { $helperOk = $false }
    } catch { $helperOk = $false }
}
if ($helperOk -and -not (Test-SubtitleDeps)) {
    Log 'Installing auto subtitle packages (faster-whisper, soundcard)...'
    & $VenvPy -m pip install -r (Join-Path $HelperDir 'requirements.txt')
    if ($LASTEXITCODE -ne 0) { Log 'Subtitle packages: pip install failed.' Red; $failed = $true }
}
if ($helperOk) {
    Log 'Helper: Python environment, packages and model are already installed.' Green
} else {
    try {
        $py = Find-SystemPython
        if (-not $py) { $py = Install-Python }
        if (-not $py) { throw 'Python 3 could not be installed automatically. Install Python 3.12 from python.org and run Setup again.' }
        Log "Using Python: $py"
        Install-HelperEnv $py
        if ((Test-HelperEnv) -and (Test-Path (Join-Path $HelperDir 'model')) -and (Test-Path (Join-Path $HelperDir 'tokenizer'))) {
            Log 'Helper: installed OK.' Green
        } else {
            Log 'Helper: installation incomplete.' Red
            $failed = $true
        }
    } catch {
        Log "Helper: FAILED - $($_.Exception.Message)" Red
        $failed = $true
    }
}

# 4. Models for the extra languages (setup_model.py skips the ones already there)
if (-not $failed -and ((-not (Test-ExtraModels)) -or (-not (Test-SubtitleModel)))) {
    Log 'Downloading missing translation / subtitle models...'
    Push-Location $HelperDir
    try {
        & $VenvPy (Join-Path $HelperDir 'setup_model.py')
        if ($LASTEXITCODE -ne 0) { throw 'Model setup failed.' }
    } catch { Log "Models: FAILED - $($_.Exception.Message)" Red; $failed = $true }
    finally { Pop-Location }
}

if ($failed) {
    Log '=== Setup finished with errors. See messages above. ===' Red
    exit 1
}
Log '=== Setup complete. You can now start LensTL_Launcher.exe ===' Green
exit 0
