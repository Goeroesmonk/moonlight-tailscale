<#
.SYNOPSIS
  One-command Windows build for Moonlight + embedded Tailscale (tsbridge).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\build.ps1
  powershell -ExecutionPolicy Bypass -File .\build.ps1 -Debug
  powershell -ExecutionPolicy Bypass -File .\build.ps1 -QtVersion 6.8.3 -QtRoot D:\Qt

  Installs anything missing (Git, Go, Python, Visual Studio C++ tools, Qt), builds
  everything, and puts a runnable copy in .\dist.
#>
param(
    [string]$QtVersion = "6.8.3",
    [string]$QtRoot = "$env:LOCALAPPDATA\Qt",
    [switch]$Debug
)

$ErrorActionPreference = "Stop"
$Config = if ($Debug) { "debug" } else { "release" }
$Repo = $PSScriptRoot
Set-Location $Repo

function Step($msg) { Write-Host "`n==> $msg" -ForegroundColor Cyan }
function Have($cmd) { [bool](Get-Command $cmd -ErrorAction SilentlyContinue) }
function Refresh-Path {
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" +
                [Environment]::GetEnvironmentVariable("Path", "User")
}
function Winget-Install($id, $extra = @()) {
    if (-not (Have winget)) { throw "winget not found. Install 'App Installer' from the Microsoft Store." }
    # --scope user: installs into your profile, no admin rights needed
    winget install --id $id -e --scope user --accept-source-agreements --accept-package-agreements @extra
    Refresh-Path
}
$IsAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
    ).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

# Portable Go (zip extracted into your profile) - no installer, no admin
function Install-GoPortable {
    $dest = Join-Path $env:LOCALAPPDATA "moonlight-build\go"
    if (-not (Test-Path "$dest\go\bin\go.exe")) {
        $rel = (Invoke-RestMethod "https://go.dev/dl/?mode=json")[0].version
        $zip = Join-Path $env:TEMP "$rel.windows-amd64.zip"
        Invoke-WebRequest "https://go.dev/dl/$rel.windows-amd64.zip" -OutFile $zip
        New-Item -ItemType Directory -Force $dest | Out-Null
        Expand-Archive $zip -DestinationPath $dest -Force
        Remove-Item $zip
    }
    $env:Path = "$dest\go\bin;$env:Path"
}

if ($Repo.Length -gt 40) {
    Write-Warning "Repo path is long ($Repo). Windows path limits can break the build; C:\mq is safer."
}

# --- Tools -------------------------------------------------------------------
Step "Checking tools"
if (-not (Have git))    { Winget-Install "Git.Git" }
if (-not (Have go))     { Install-GoPortable }
if (-not (Have python)) { Winget-Install "Python.Python.3.12" }

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = $null
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if (-not $vsPath -and -not $IsAdmin) {
    throw @"
The Microsoft C++ compiler (MSVC) is not installed, and Microsoft only ships it as an
installer that needs admin rights - there is no way around that for Visual Studio.
Do ONE of these:
  * Ask an administrator to install "Visual Studio Build Tools" with the
    "Desktop development with C++" workload, once. Everything else in this script
    (Go, Qt, Python, the build itself) then runs without admin.
  * Or build on a PC that already has it, and copy the resulting dist folder here.
"@
}
if (-not $vsPath) {
    Step "Installing Visual Studio 2022 Community with C++ tools (large download)"
    Winget-Install "Microsoft.VisualStudio.2022.Community" @("--override",
        "--passive --wait --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended")
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) { throw "Visual Studio C++ tools still not found after install." }
}

# --- Qt ----------------------------------------------------------------------
Step "Checking Qt $QtVersion"
$qtBin = Get-ChildItem -Path $QtRoot -Directory -ErrorAction SilentlyContinue |
    ForEach-Object { Join-Path $_.FullName "msvc2022_64\bin" } |
    Where-Object { Test-Path (Join-Path $_ "qmake.exe") } |
    Sort-Object -Descending | Select-Object -First 1
if (-not $qtBin) {
    Step "Installing Qt $QtVersion via aqtinstall"
    python -m pip install --upgrade aqtinstall
    python -m aqt install-qt windows desktop $QtVersion win64_msvc2022_64 -O $QtRoot
    if ($LASTEXITCODE -ne 0) {
        throw "aqt failed. Run 'python -m aqt list-qt windows desktop' and pass an available version with -QtVersion."
    }
    $qtBin = Join-Path $QtRoot "$QtVersion\msvc2022_64\bin"
}
Write-Host "Using Qt at $qtBin"

# --- Submodules and prebuilt libs --------------------------------------------
Step "Fetching submodules and prebuilt dependencies"
git -c core.longpaths=true submodule update --init --recursive
if (-not (Test-Path "$Repo\libs\windows")) {
    & powershell -ExecutionPolicy Bypass -File "$Repo\setup-deps.ps1"
    if ($LASTEXITCODE -ne 0) { throw "setup-deps.ps1 failed" }
}

# --- Load the MSVC x64 environment -------------------------------------------
Step "Loading Visual Studio build environment"
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
cmd /c "`"$vcvars`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}
$env:Path = "$qtBin;$env:Path"

# --- Build Moonlight ---------------------------------------------------------
Step "Building Moonlight ($Config)"
& qmake moonlight-qt.pro
if ($LASTEXITCODE -ne 0) { throw "qmake failed" }
& nmake $Config
if ($LASTEXITCODE -ne 0) { throw "nmake failed" }

# --- Build tsbridge ----------------------------------------------------------
Step "Building tsbridge (embedded Tailscale)"
Push-Location "$Repo\tsbridge"
& go build -ldflags "-s -w" -o "$Repo\tsbridge.exe" .
$goExit = $LASTEXITCODE
Pop-Location
if ($goExit -ne 0) { throw "go build failed" }

# --- Package -----------------------------------------------------------------
Step "Packaging into .\dist"
$dist = Join-Path $Repo "dist"
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory $dist | Out-Null
$exe = Get-ChildItem -Path "$Repo\app" -Recurse -Filter "Moonlight.exe" |
    Where-Object { $_.FullName -match "\\$Config\\" } | Select-Object -First 1
if (-not $exe) { throw "Moonlight.exe not found after build" }
Copy-Item $exe.FullName $dist
Copy-Item "$Repo\tsbridge.exe" $dist
$deployMode = if ($Debug) { "--debug" } else { "--release" }
& windeployqt.exe $deployMode --qmldir "$Repo\app\gui" "$dist\Moonlight.exe"
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

# Runtime DLLs (SDL2, FFmpeg, opus, ...) from the prebuilt libs, plus AntiHooking.dll
$arch = if ($env:VSCMD_ARG_TGT_ARCH -eq "arm64") { "arm64" } else { "x64" }
Get-ChildItem "$Repo\libs\windows\lib\$arch" -Filter *.dll -ErrorAction SilentlyContinue |
    Copy-Item -Destination $dist
$anti = Join-Path $Repo "AntiHooking\$Config\AntiHooking.dll"
if (Test-Path $anti) { Copy-Item $anti $dist } else { Write-Warning "AntiHooking.dll not found at $anti" }

Step "Done"
Write-Host "Run: $dist\Moonlight.exe" -ForegroundColor Green
