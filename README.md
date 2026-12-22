# xpr-dl-updates

Public native runtime and source for **Xpr-DL**. The application repository
stays private; this repository only hosts the pieces other people need to build
or run the native mpv dependency.

## Contents

- `src/addon.cpp` - N-API bridge that creates a child window inside the Electron
  window and lets mpv render into it (`wid`).
- `binding.gyp` - node-gyp build definition.
- `include/mpv/` - libmpv headers.
- `lib/mpv.lib`, `lib/mpv.def` - import library and exports for linking.
- `package.json` / `package-lock.json` - build dependencies.

The compiled files are published as release assets, not committed:

- `libmpv-2.dll` - mpv runtime (`v0.42.0-303-gaf4a2cd74`).
- `xuper_mpv.node` - the addon, built for **Electron 45 x64** on Windows.

## Download

[mpv-libmpv release](https://github.com/ernestleft/xpr-dl-updates/releases/tag/mpv-libmpv)

Keep `libmpv-2.dll` where the Windows loader can find it: next to the executable
or in a directory added to `PATH` (the app's `index.js` prepends
`third_party/lib`).

## Build (Windows x64)

Requirements: Visual Studio Build Tools with the C++ workload, Python 3,
Node.js 18+ and the Electron 45 headers.

```powershell
npm install
npx node-gyp rebuild --target=45.3.2 --dist-url=https://electronjs.org/headers
```

Or with electron-rebuild:

```powershell
npx electron-rebuild -v 45.3.2
```

The output is `build/Release/xuper_mpv.node`.

## Update manifest

`manifest.json` follows the format read by the app's `update-check.js`
(`version`, `notes`, `publishedAt`, `assets`, `sha256`). Point the app's
`update-url.txt` at its raw URL when you want the app to use it. The `assets`
and `sha256` entries stay empty until there is a downloadable release.

## Splash texts

`splash.json` holds the two texts shown on the loading screen: `message` (the
custom line) and `credit` (the bottom credit). They are stored as base32 + XOR,
not plain text. To generate a new value:

```powershell
node tools/encode-splash.js "¿Qué es la realidad?"
```

Paste the output into `splash.json`; the app reads it on every boot.

## License

Third-party components keep their own licenses. See [NOTICE.md](NOTICE.md) and
the license texts in this repository.
