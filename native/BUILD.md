# Building the x64 client and LAN discovery tool

Run these commands from the repository root. See [prerequisites](../README.md#build-on-windows) for the compiler, Python and Pillow. Both scripts default to `release`. Set `BHD_BUILD=debug` to keep symbols and enable easier stepping. Each invocation rebuilds the selected target.

## Visual Studio

Use the x64 Native Tools Command Prompt.

```bat
build.cmd
network\build.cmd
```

For a debug build, run `set BHD_BUILD=debug` before those commands. Clear the setting with `set BHD_BUILD=`. Both profiles write to `dist\native\BHD64.exe` and `dist\bhd-lan.exe`. Keep the matching debug PDB beside each executable when debugging.

The scripts share [msvc.cmd](../msvc.cmd). Release enables full optimization, whole-program optimization and link-time code generation. Debug disables optimization and enables runtime checks. Both use a static runtime, precise floating-point math, stack checks, Control Flow Guard, high-entropy ASLR and DEP.

## GCC and MinGW-w64

```sh
sh native/build.sh
sh network/build.sh
BHD_BUILD=debug sh native/build.sh ../dist/debug/native
BHD_BUILD=debug sh network/build.sh ../dist/debug
```

The optional output directory is relative to the script's directory. The client is a Windows executable. On Linux the network script builds a native `bhd-lan` and also builds `bhd-lan.exe` if the cross-compiler is installed. Override the tools with `CXX`, `MINGW_CXX`, `MINGW_WINDRES` or `PYTHON` as needed.

Release uses GCC `-O3` with two link-time optimization workers and unused section removal for the client. LAN discovery uses `-O2`. Both strip symbols. Debug uses `-Og -g` and keeps frame pointers. The client disables floating-point contraction and keeps the baseline x64 instruction set for consistent simulation across machines.

Both profiles enable strong stack protection. Windows builds request high-entropy ASLR and DEP. Linux discovery uses PIE, full RELRO, a non-executable stack and fortified library calls.

## Checks

From Linux, run the discovery fixtures and inspect the release binaries.

```sh
python3 -B network/fixtures.py "$PWD/dist/bhd-lan"
python3 -B network/fixtures.py wine "$PWD/dist/bhd-lan.exe"
readelf -hldW dist/bhd-lan
x86_64-w64-mingw32-objdump -p dist/native/BHD64.exe
```

Look for PIE, GNU_RELRO, BIND_NOW and a writable, non-executable GNU_STACK on Linux. Check HIGH_ENTROPY_VA, DYNAMIC_BASE, NX_COMPAT and a relocation directory on Windows. For MSVC use `dumpbin /headers /loadconfig` to check Control Flow Guard as well.

On Windows, verify map loading against both installed campaigns.

```bat
py -3 native\check.py dist\native\BHD64.exe "C:\Games\Delta Force Black Hawk Down"
```

The sanitizer suites in `native/test.sh` and `network/test.sh` use independent compiler settings.
