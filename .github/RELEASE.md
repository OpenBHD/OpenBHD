## Client and mission editor

Both archives include the native game, 3D mission editor, scene previews and scripting tools. Choose the package for your operating system. The Linux archive also contains the Windows client for Wine.

### Getting started

Extract the whole folder. Start `dist/native/BHD64` on Linux or `dist/native/BHD64.exe` on Windows and select your installed game. For mission editing, use `sh editor.sh` or `Editor.cmd` with Python 3.10 or newer.

### Compatibility

Keep an independent backup of missions and saves. Use the same OpenBHD version for LAN games. Retail clients cannot join. Campaign scripting, vehicles and original save compatibility are still in development.

[Controls and setup](https://openbhd.github.io/docs.html) · [Mission status](https://openbhd.github.io/roadmap.html)

### Verify the download

Compare the package with `SHA256SUMS`. To verify its GitHub provenance, replace `FILE` with the downloaded filename.

```sh
gh attestation verify FILE --repo OpenBHD/OpenBHD
```
