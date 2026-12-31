# Build the client and editor in Docker

Run this command at the root of the OpenBHD checkout with Docker Buildx. Use the source checkout as the build context. Keep the retail game directory outside it.

```sh
docker buildx build --platform linux/amd64 -f Dockerfile.build --output type=local,dest=dist/docker .
```

The build exports two archives directly to your computer.

| File in `dist/docker` | Contents |
| --- | --- |
| `BHD-Editor-Linux-x64.zip` | Linux Vulkan client, editor and native tools. Includes the Windows client for Wine compatibility. |
| `BHD-Editor-Windows-x64.zip` | Windows Vulkan client and editor tools cross-compiled with MinGW-w64. |

Add `--target linux` or `--target windows` before the final dot to export one archive. Linux builds compile the Windows client as well. The Windows target skips the Linux client.

The Ubuntu 26.04 builder requires an x86-64 Linux container environment or AMD64 emulation. It downloads packages from Ubuntu and checks pinned SHA-256 digests for OpenBHD-Renderer and the SDL3 MinGW SDK. No graphics device or installed game is needed to compile.

## Run the result

Extract the archive and open `BHD-Editor/Start.txt`. Install Python 3.10 or newer for the editor. Open `Editor.cmd` on Windows. Keep the bundled `SDL3.dll` beside `BHD64.exe`. On Ubuntu 26.04 install `libsdl3-0` and your graphics driver for the native client. From the extracted `BHD-Editor` directory run

```sh
sh editor.sh "$HOME/Games/Delta Force Black Hawk Down"
```

Replace the example with the directory containing your copy of the game. Team Sabre missions need the expansion data. To use the companion launcher, rename the extracted `BHD-Editor` folder to `OpenBHD` beside `OpenBHD-Launcher`.

## Build the Windows Vulkan client without Docker

Choose one compiler. Both builds write the executable, SDL3 runtime and license to `dist/native`. Keep those files together. A current graphics driver provides Vulkan. Set `BHD_VIDEO=software` before starting the client to bypass Vulkan for troubleshooting.

### Visual Studio

Install the [Windows build prerequisites](README.md#build-on-windows) and Git. Open the **x64 Native Tools Command Prompt** in the OpenBHD checkout. Run these commands once to clone the renderer alongside the engine and install the verified SDL3 and glslang development files.

```bat
git clone https://github.com/OpenBHD/OpenBHD-Renderer.git ..\OpenBHD-Renderer
py -3 native\fetch_vulkan_msvc.py
```

Build from the same checkout. If the renderer lives elsewhere, set `OPENBHD_RENDERER` to its absolute path.

```bat
set BHD_VULKAN=1
build.cmd
```

For a standalone build without SDL, clear the variable with `set BHD_VULKAN=` and run `build.cmd` again.

### MinGW

Open the **MSYS2 UCRT64** shell in your OpenBHD checkout. Install the compiler, shader tools and Python dependencies.

```sh
pacman -S --needed git curl tar mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-glslang mingw-w64-ucrt-x86_64-python-pillow
```

Clone the renderer beside this checkout and download the verified SDL3 development kit once.

```sh
git clone https://github.com/OpenBHD/OpenBHD-Renderer.git ../OpenBHD-Renderer
sh native/fetch_sdl_mingw.sh dist/sdl
```

Run the following commands for each build. If the renderer lives elsewhere, set `OPENBHD_RENDERER` to its absolute path.

```sh
export SDL3_MINGW="$PWD/dist/sdl/x86_64-w64-mingw32"
BHD_VULKAN=1 sh native/build.sh
```

Run `sh native/build.sh` without the Vulkan option for a standalone executable. See [build options](native/BUILD.md) for debug builds.
