# Moonlight PC

[Moonlight PC](https://moonlight-stream.org) is an open source PC client for NVIDIA GameStream and [Sunshine](https://github.com/LizardByte/Sunshine).

Moonlight also has mobile versions for [Android](https://github.com/moonlight-stream/moonlight-android) and [iOS](https://github.com/moonlight-stream/moonlight-ios).

You can follow development on our [Discord server](https://moonlight-stream.org/discord) and help translate Moonlight into your language on [Weblate](https://hosted.weblate.org/projects/moonlight/moonlight-qt/).

 [![Build](https://img.shields.io/github/actions/workflow/status/moonlight-stream/moonlight-qt/build.yml?branch=master)](https://github.com/moonlight-stream/moonlight-qt/actions/workflows/build.yml?query=branch%3Amaster)
 [![Downloads](https://img.shields.io/github/downloads/moonlight-stream/moonlight-qt/total)](https://github.com/moonlight-stream/moonlight-qt/releases)
 [![Translation Status](https://hosted.weblate.org/widgets/moonlight/-/moonlight-qt/svg-badge.svg)](https://hosted.weblate.org/projects/moonlight/moonlight-qt/)

## Features
 - Hardware accelerated video decoding on Windows, Mac, and Linux
 - H.264, HEVC, and AV1 codec support (AV1 requires Sunshine and a supported host GPU)
 - YUV 4:4:4 support (Sunshine only)
 - HDR streaming support
 - 7.1 surround sound audio support
 - 10-point multitouch support (Sunshine only)
 - Gamepad support with force feedback and motion controls for up to 16 players
 - Support for both pointer capture (for games) and direct mouse control (for remote desktop)
 - Support for passing system-wide keyboard shortcuts like Alt+Tab to the host
 
## Downloads
- [Windows, macOS, and Steam Link](https://github.com/moonlight-stream/moonlight-qt/releases)
- [Snap (for Ubuntu-based Linux distros)](https://snapcraft.io/moonlight)
- [Flatpak (for other Linux distros)](https://flathub.org/apps/details/com.moonlight_stream.Moonlight)
- [AppImage](https://github.com/moonlight-stream/moonlight-qt/releases)
- [Raspberry Pi 4 and 5](https://github.com/moonlight-stream/moonlight-docs/wiki/Installing-Moonlight-Qt-on-Raspberry-Pi-4)
- [Generic ARM 32-bit and 64-bit Debian packages](https://github.com/moonlight-stream/moonlight-docs/wiki/Installing-Moonlight-Qt-on-ARM%E2%80%90based-Single-Board-Computers) (not for Raspberry Pi)
- [Experimental RISC-V Debian packages](https://github.com/moonlight-stream/moonlight-docs/wiki/Installing-Moonlight-Qt-on-RISC%E2%80%90V-Single-Board-Computers)
- [NVIDIA Jetson and Nintendo Switch (Ubuntu L4T)](https://github.com/moonlight-stream/moonlight-docs/wiki/Installing-Moonlight-Qt-on-Linux4Tegra-(L4T)-Ubuntu)

### Nightly Builds
- [Downloads](https://nightly.link/moonlight-stream/moonlight-qt/workflows/build/master)

#### Special Thanks

[![Hosted By: Cloudsmith](https://img.shields.io/badge/OSS%20hosting%20by-cloudsmith-blue?logo=cloudsmith&style=flat-square)](https://cloudsmith.com)

Hosting for Moonlight's Debian and L4T package repositories is graciously provided for free by [Cloudsmith](https://cloudsmith.com).

## Tailscale support (this fork)
This fork can reach hosts over your tailnet **without admin rights**. It embeds a userspace Tailscale node (`tsbridge.exe`, built from [`tsbridge/`](tsbridge)) that forwards the host's Moonlight ports to `127.0.0.1`.

1. Build `tsbridge.exe` (see below) and put it next to `Moonlight.exe`.
2. In Moonlight, open **Settings** and tick **Connect through built-in Tailscale**. Optionally paste a Tailscale auth key; if you leave it blank, a login page opens in your browser on first use.
3. Add your PC by its Tailscale address (`100.x.y.z` or `name.tailnet.ts.net`).

Limitations: one tailnet host at a time (ports are forwarded 1:1 on loopback), and a local Sunshine/GFE on the same ports will conflict. This fork targets **Windows only**; macOS, Linux and Steam Link code has been removed.

## Building (Windows only)

### Requirements
* [Git](https://git-scm.com/)
* Visual Studio 2022 or 2026 with the **Desktop development with C++** workload (MSVC). MinGW is not supported.
* Qt 6 for **MSVC 2022 64-bit** with the Qt Quick, Qt SVG and Qt Declarative modules (the Qt online installer, or `aqtinstall`)
* [Go](https://go.dev/) 1.22 or later (to build `tsbridge.exe`)
* [7-Zip](https://www.7-zip.org/) (only if building installers for other PCs)
* Graphics Tools (only for debug builds): `dism /online /add-capability /capabilityname:Tools.Graphics.DirectX~~~~0.0.1.0`

### Install the tools with winget
```powershell
winget install --id Git.Git -e
winget install --id Microsoft.VisualStudio.2022.Community -e --override "--passive --wait --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended"
winget install --id GoLang.Go -e
winget install --id Python.Python.3.12 -e
winget install --id 7zip.7zip -e
```
Qt is not on winget. Install it with Python after the commands above (open a new terminal first):
```powershell
pip install aqtinstall
aqt list-qt windows desktop
aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O C:\Qt
```
Use any 6.x version that `aqt list-qt` shows; replace `6.8.3` accordingly.

### Build steps
Clone with a short path (Windows path limits break the submodules otherwise):
```powershell
git -c core.longpaths=true clone --recurse-submodules https://github.com/Goeroesmonk/moonlight-tailscale.git C:\mq
cd C:\mq
powershell -ExecutionPolicy Bypass -File .\setup-deps.ps1
```
Then, in an **x64 Native Tools Command Prompt for VS**:
```bat
set PATH=C:\Qt.8.3\msvc2022_64in;%PATH%
cd C:\mq
qmake moonlight-qt.pro
nmake release
cd tsbridge
go build -ldflags "-s -w" -o ..ppelease	sbridge.exe .
cd ..
C:\Qt.8.3\msvc2022_64in\windeployqt.exe --qmldir app\gui appelease\Moonlight.exe
```
The result is in `appelease\`. Run `Moonlight.exe` from there.

For an installer, use `scriptsuild-arch.bat release` and `scripts\generate-bundle.bat` from a Qt command prompt with 7-Zip on `%PATH%`.

## Contribute
1. Fork us
2. Write code
3. Send Pull Requests

Check out our [website](https://moonlight-stream.org) for project links and information.
