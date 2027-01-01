## OpenBHD client

Choose the archive for your operating system. The [mission editor](https://github.com/OpenBHD/OpenBHD-Editor) is a separate download.

### Getting started

Extract the whole folder. Start `dist/native/BHD64` on Linux or `dist/native/BHD64.exe` on Windows and select your installed game.

### Compatibility

Keep an independent backup of missions and saves. Use the same OpenBHD version for LAN games. Retail clients cannot join. Campaign scripting, vehicles and original save compatibility are still in development.

[Controls and setup](https://openbhd.github.io/docs.html) · [Mission status](https://openbhd.github.io/roadmap.html)

### Verify the download

Compare the package with `SHA256SUMS`. To verify its GitHub provenance, replace `FILE` with the downloaded filename.

```sh
gh attestation verify FILE --repo OpenBHD/OpenBHD
```
