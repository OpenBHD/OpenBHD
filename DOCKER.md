# Build the client and editor in Docker

Run this command at the root of the OpenBHD checkout with Docker Buildx. Use the source checkout as the build context. Keep the retail game directory outside it.

```sh
docker buildx build --platform linux/amd64 -f Dockerfile.build --output type=local,dest=dist/docker .
```

The build exports two archives directly to your computer.

| File in `dist/docker` | Contents |
| --- | --- |
| `BHD-Editor-Linux-x64.zip` | Linux client with Vulkan presentation, editor and native tools. Includes the Windows client for Wine compatibility. |
| `BHD-Editor-Windows-x64.zip` | Windows client and editor tools cross-compiled with MinGW-w64. |

Add `--target linux` or `--target windows` before the final dot to export one archive. Linux builds compile the Windows client as well. The Windows target skips the Vulkan presenter build.

The Ubuntu 26.04 builder requires an x86-64 Linux container environment or AMD64 emulation. It downloads packages from Ubuntu and checks the Linux renderer source against a pinned SHA-256 digest. No graphics device or installed game is needed to compile.

## Run the result

Extract the archive and open `BHD-Editor/Start.txt`. Install Python 3.10 or newer for the editor. Open `Editor.cmd` on Windows. On Ubuntu 26.04 install `libsdl3-0` and your graphics driver for the native client. From the extracted `BHD-Editor` directory run

```sh
sh editor.sh "$HOME/Games/Delta Force Black Hawk Down"
```

Replace the example with the directory containing your copy of the game. Team Sabre missions need the expansion data. To use the companion launcher, rename the extracted `BHD-Editor` folder to `OpenBHD` beside `OpenBHD-Launcher`.
