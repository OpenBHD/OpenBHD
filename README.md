# OpenBHD

[Project website](https://openbhd.github.io/) · [Documentation](https://openbhd.github.io/docs.html)

[![Build and test](https://github.com/OpenBHD/OpenBHD/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD/actions/workflows/build.yml)
[![Nightly](https://github.com/OpenBHD/OpenBHD/actions/workflows/nightly.yml/badge.svg?branch=master)](https://github.com/OpenBHD/OpenBHD/actions/workflows/nightly.yml)
[![License](https://img.shields.io/badge/license-MIT-536143)](LICENSE)

OpenBHD is an independent 64-bit C++17 engine and 3D mission editor for *Delta Force: Black Hawk Down* and *Team Sabre*. It reads the maps, models, audio and scripts from your installed game. **You need your own copy of the game.** Install Team Sabre to play its missions.

[![Four mission views from the 64-bit client](screenshots/campaigns.webp)](screenshots/campaigns.webp)

## Project status

[![Roadmap progress](https://openbhd.github.io/progress.svg)](https://openbhd.github.io/roadmap.html)

OpenBHD is in development. There are no stable release binaries yet. Experimental nightlies are available for testing. Expect differences in AI, vehicles, scripting and saves.

The badge averages the [roadmap checks](TODO.md#progress) with equal weight. It measures test coverage and milestones. See the [campaign table](https://openbhd.github.io/roadmap.html#campaigns) for mission-specific gaps and the [verification counts](TODO.md#progress) for completed comparisons against the original game.

The Windows and Linux clients share a Vulkan renderer. Software rendering is available on both platforms. [LAN co-op](native/COOP.md) supports two to four players running matching OpenBHD builds. Original clients cannot join these sessions.

## Features

- **Campaigns**. Load 27 missions and the training range. Use the title and pause menus, save slots and checkpoint previews. Only one mission has an automated completion so far.
- **Display and audio**. Choose Vulkan, software display or OpenGL presentation with CPU rendering. Sound settings include spatial playback and headphones.
- **LAN play**. Start a fixed roster of two to four in co-op or up to 32 in competitive modes. The dedicated host supports bots for practice.
- **Mission editor**. Inspect terrain, objects and scripts in 3D. Trace events in the debugger, profile a scene and playtest changes. The optional MCP server starts disabled.
- **Crash review**. Inspect a short fault summary before sharing it. [Privacy and disable switches](CRASHES.md)

## Companion projects

| Project | Purpose |
| --- | --- |
| [Launcher](https://github.com/OpenBHD/OpenBHD-Launcher) | Start the client, editor or dedicated server from one window. |
| [Dedicated server](https://github.com/OpenBHD/OpenBHD-Server) | Host up to 32 players in competitive modes or 2 to 4 in co-op. Includes a desktop console, optional RCON and Docker Compose. |
| [Vulkan renderer](https://github.com/OpenBHD/OpenBHD-Renderer) | Render OpenBHD on Windows and Linux. Includes a separate bridge for the original game. |
| [Pterodactyl egg](https://github.com/OpenBHD/OpenBHD-Pterodactyl) | Run the dedicated host on a Wings node. |
| [Weapons](https://github.com/OpenBHD/OpenBHD-Weapons) | Install the classic single-player mod in a separate copy. Requires Team Sabre 1.4.0.20. |

Keep these checkouts next to the OpenBHD folder for launcher discovery. Only the original 32-bit game uses the Windows bridge.

## Docker and nightly builds

[Build with Docker](DOCKER.md) or download a [nightly build](https://github.com/OpenBHD/OpenBHD/actions/workflows/nightly.yml). Sign in to GitHub, open the latest run with a successful **build** job and download the artifact. Extract it and verify the files with `sha256sum -c SHA256SUMS`.

Verify the extracted package with the GitHub CLI. Substitute the Windows filename when appropriate.

```sh
gh attestation verify BHD-Editor-Linux-x64.zip --repo OpenBHD/OpenBHD
```

The nightly job checks `master` daily. Changes to the build container or nightly workflow trigger an immediate check. A commit that already built successfully is skipped. Failed builds retry on the next check. Artifacts expire after 14 days.

## Build on Windows

Install [Git](https://git-scm.com/downloads), [Python 3.13](https://www.python.org/downloads/windows/) with the Python launcher and [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) with **Desktop development with C++** and the Windows SDK.

Open **x64 Native Tools Command Prompt for VS 2022** and run

```bat
git clone https://github.com/OpenBHD/OpenBHD.git
git clone https://github.com/OpenBHD/OpenBHD-Renderer.git
cd OpenBHD
py -3 -m pip install Pillow
py -3 native\fetch_vulkan_msvc.py
set BHD_VULKAN=1
build.cmd
dist\native\BHD64.exe
```

Select your installed `dfbhd.exe` when prompted. For enhanced graphics, run `dist\native\Enhanced.cmd`.

Run the SDK download once. Keep `SDL3.dll` and `SDL3-LICENSE.txt` beside `BHD64.exe`. For a standalone software build, skip the renderer and SDK downloads and run `set BHD_VULKAN=0` before `build.cmd`.

## Build on Linux

On Ubuntu 26.04, install a Vulkan driver for your GPU. Then install the build tools and clone both repositories into the same directory.

```sh
sudo apt install git g++ make pkg-config python3-pil libsdl3-dev libcurl4-openssl-dev glslang-tools
git clone https://github.com/OpenBHD/OpenBHD.git
git clone https://github.com/OpenBHD/OpenBHD-Renderer.git
cd OpenBHD
BHD_VULKAN=1 sh native/build_linux.sh
dist/native/BHD64 --enhanced "$HOME/Games/Delta Force Black Hawk Down" BH13
```

Replace the example path with your game folder. Omit `BH13` to open the main menu. Press **Esc** to pause solo play. Choose **Options** for fullscreen, the edge filter and [audio settings](native/AUDIO.md). The x64 client runs directly on Wayland and X11. Use **F** for the map, **F5** to save, **F9** to load and **F11** for fullscreen. The Windows settings and save browser are still separate.

Both clients keep the scene on the GPU through lighting, reflections, particles, night vision and weapon optics. The CPU prepares visible geometry, terrain samples, wave data and HUD artwork. The native client runs without the Windows bridge.

Set `BHD_MESHES=cpu` to compare software geometry with the same Vulkan display. On older GPUs, set `BHD_VIDEO=opengl` for OpenGL 2.1 presentation and filtering with CPU scene rendering. Use `BHD_VIDEO=software` for software display. For a software build, skip the renderer checkout and run `BHD_VULKAN=0 sh native/build_linux.sh`. Set `BHD_MUTE=1` to silence game audio.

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

Game names and trademarks belong to their respective owners. Use a licensed installation and keep game archives, saves and private server data out of public contributions.
