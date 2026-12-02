# Moonlight PC

[Moonlight PC](https://moonlight-stream.org) is an open source PC client for NVIDIA GameStream and [Sunshine](https://github.com/LizardByte/Sunshine).

## Features
 - Hardware accelerated video decoding on Windows
 - H.264, HEVC, and AV1 codec support (AV1 requires Sunshine and a supported host GPU)
 - YUV 4:4:4 support (Sunshine only)
 - HDR streaming support
 - 7.1 surround sound audio support
 - 10-point multitouch support (Sunshine only)
 - Gamepad support with force feedback and motion controls for up to 16 players
 - Support for both pointer capture (for games) and direct mouse control (for remote desktop)
 - Support for passing system-wide keyboard shortcuts like Alt+Tab to the host
 
## Built-in VPN: Tailscale or WireGuard (no admin rights)
This fork can reach your PC over a VPN **without admin rights and without a TUN driver**. It embeds a userspace VPN node (`tsbridge.exe`, built from [`tsbridge/`](tsbridge)) that forwards the host's Moonlight ports to `127.0.0.1`.

1. Put `tsbridge.exe` next to `Moonlight.exe` (the build script does this).
2. In Moonlight, open **Settings** and tick **Connect through built-in VPN**, then pick a mode:
   * **Tailscale**: optionally paste an auth key; if you leave it blank, a login page opens in your browser on first use. Add the PC by its Tailscale IP (`100.x.y.z`), short name (`hd-pc-thomas`) or `name.tailnet.ts.net`.
   * **WireGuard**: enter the full path to a standard WireGuard `.conf` file. Add the PC by its IP address inside the tunnel; any IP covered by the config's `AllowedIPs` (other than `0.0.0.0/0`) goes through the tunnel.
3. Leave the settings page (this saves them), then add the PC.

Limitations: one VPN host at a time (ports are forwarded 1:1 on loopback), and a local Sunshine/GFE on the same ports will conflict. This fork targets **Windows only**.

## Building (Windows only)

### Easy way (one command)
```powershell
git -c core.longpaths=true clone --recurse-submodules https://github.com/Goeroesmonk/moonlight-tailscale.git C:\mq
cd C:\mq
powershell -ExecutionPolicy Bypass -File .\build.ps1
```
`build.ps1` needs **no admin rights**: it installs Go (portable), Python and Qt into your user profile and fetches dependencies. The one exception is the Microsoft C++ compiler (MSVC, via Visual Studio or Build Tools): if it isn't installed, an administrator has to install it once. It then fetches dependencies, builds Moonlight and `tsbridge.exe`, and puts a runnable copy in `dist\`. Run `dist\Moonlight.exe`.

Options: `-Debug` for a debug build, `-QtVersion 6.8.3` to pick a Qt version (see `python -m aqt list-qt windows desktop`), `-QtRoot D:\Qt` to change where Qt is installed (default `%LOCALAPPDATA%\Qt`). The first run downloads several GB (Visual Studio and Qt), so it takes a while.

### Manual way
Requirements: Git, Visual Studio 2022/2026 with the **Desktop development with C++** workload (MSVC; MinGW is not supported), Qt 6 for MSVC 2022 64-bit, Go 1.22+. Install them with winget:
```powershell
winget install --id Git.Git -e
winget install --id Microsoft.VisualStudio.2022.Community -e --override "--passive --wait --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended"
winget install --id GoLang.Go -e
winget install --id Python.Python.3.12 -e
pip install aqtinstall
aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O C:\Qt
```
Then, in an **x64 Native Tools Command Prompt for VS**, from the repo root:
```bat
powershell -ExecutionPolicy Bypass -File .\setup-deps.ps1
set PATH=C:\Qt\6.8.3\msvc2022_64\bin;%PATH%
qmake moonlight-qt.pro
nmake release
cd tsbridge
go build -ldflags "-s -w" -o ..\app\release\tsbridge.exe .
cd ..
windeployqt.exe --qmldir app\gui app\release\Moonlight.exe
```
For an installer, use `scripts\build-arch.bat release` and `scripts\generate-bundle.bat` from a Qt command prompt with 7-Zip on `%PATH%`.

## Contribute
1. Fork us
