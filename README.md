# OpenBHD

[Project website](https://openbhd.github.io/OpenBHD/) · [Documentation](https://openbhd.github.io/OpenBHD/docs.html)

[![Build and test](https://github.com/OpenBHD/OpenBHD/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD/actions/workflows/build.yml) [![License](https://img.shields.io/badge/license-MIT-536143)](LICENSE)

OpenBHD is an independent 64-bit C++17 engine and 3D mission editor for *Delta Force: Black Hawk Down* and *Team Sabre*. It reads the maps, models, audio and scripts from your installed game. **You need your own copy of the game.** Install Team Sabre to play its missions.

[![Four mission views from the 64-bit client](screenshots/campaigns.webp)](screenshots/campaigns.webp)

## Project status

**Overall roadmap progress is 69.1%.** This is the average of the ten [roadmap checks](TODO.md#progress), weighted equally. It measures test coverage and implementation milestones. It cannot predict how much work remains.

All 28 maps load. An automated player has finished Mogadishu Mile. **0 of 27 campaign missions** have been verified against the original game from start to finish. Expect differences in AI, vehicles, scripting and saves.

The client uses a CPU renderer. [LAN co-op](native/COOP.md) supports two to four players running matching OpenBHD builds. Original clients cannot join these sessions.

## Companion projects

| Project | Purpose |
| --- | --- |
| [Launcher](https://github.com/OpenBHD/OpenBHD-Launcher) | Start the client, editor or dedicated server from one window. |
| [Dedicated server](https://github.com/OpenBHD/OpenBHD-Server) | Host two to four remote players. Includes a desktop console, optional RCON and Docker Compose. |
| [Vulkan renderer](https://github.com/OpenBHD/OpenBHD-Renderer) | Run the original 32-bit game with a DXVK bridge and a 64-bit Vulkan worker. |

Keep these checkouts next to the OpenBHD folder for launcher discovery. The Vulkan renderer is optional and targets the original executable.

## Build on Windows

Install [Git](https://git-scm.com/downloads), [Python 3.13](https://www.python.org/downloads/windows/) with the Python launcher and [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) with **Desktop development with C++** and the Windows SDK.

Open **x64 Native Tools Command Prompt for VS 2022** and run

```bat
git clone https://github.com/OpenBHD/OpenBHD.git
cd OpenBHD
py -3 -m pip install Pillow
build.cmd
dist\native\BHD64.exe
```

Select your installed `dfbhd.exe` when prompted. For enhanced graphics, run `dist\native\Enhanced.cmd`.

## Build on Linux

The client runs under Wine. The editor and test tools run natively. On Ubuntu 24.04 with Wine configured, run

```sh
sudo apt install git g++ make g++-mingw-w64-x86-64-posix python3-pil python3-tk wine wine64
git clone https://github.com/OpenBHD/OpenBHD.git
cd OpenBHD
MINGW_CXX=x86_64-w64-mingw32-g++-posix sh native/build.sh
wine dist/native/BHD64.exe
```

Select your installed `dfbhd.exe`. Press **F** to switch between the map and first person. **F5** saves, **F8** opens saved missions and **F9** loads the latest save. Use **F10** for [display and mouse settings](native/DISPLAY.md) and **F11** for borderless mode. See [client controls](native/README.md) for more.

## Mission editor

[![Terrain painting and the mission debugger in the editor](screenshots/editor.webp)](screenshots/editor.webp)

Build the client first. Run the following commands from the repository root, replacing the example path with your game folder.

**Windows**

```bat
editor\build.cmd
py -3 editor\editor.py "C:\Games\Delta Force Black Hawk Down"
```

**Linux**

```sh
sh editor/build.sh
python3 -B editor/editor.py "$HOME/Games/Delta Force Black Hawk Down"
```

Open a mission in the browser and save changes to a separate project. Start with the [walkthrough](editor/GUIDE.md), [mission debugger](editor/DEBUG.md) or [mod manager](editor/MODS.md). The optional [MCP server](editor/MCP.md) is disabled by default.

## Development

[Contributing](CONTRIBUTING.md) · [Build options](native/BUILD.md) · [Test results](native/QA.md) · [Security](SECURITY.md)

**AI disclosure.** GPT 6.3 Astra and other AI models have been used for code, tests, artwork and documentation. Please include a reproducible example when reporting differences from the original game.

## License

The [MIT license](LICENSE) covers the project's code, tools and documentation. It excludes game content, screenshots, artwork and third-party materials. OpenBHD is an independent project with no affiliation to the game's publishers or developers.
