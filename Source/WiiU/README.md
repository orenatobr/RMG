# RMG for Wii U: port notes

This directory holds the Nintendo Wii U port of [RMG](https://github.com/Rosalie241/RMG) for the
[Aroma](https://aroma.foryour.cafe/) environment. It is built on the mupen64plus core, the RSP HLE plugin and the
GLideN64 video plugin, with an RMG-Core based application and a front-end whose structure follows
[snes9xgx](https://github.com/dborth/snes9xgx) with a Nintendo 64 theme.

## Status

See the table at the bottom of this file, it is updated with every change that is verified.

## How the pieces fit

| Piece | Where | Notes |
| --- | --- | --- |
| mupen64plus core | `cmake/MupenCore.cmake` | Static library, big-endian PowerPC, **interpreter only** (no PowerPC dynarec exists). |
| Static plugins | `cmake/StaticPlugin.cmake`, `osal/dynamiclib_static.c` | The Wii U has no `dlopen`. Plugins link statically and their API symbols are prefixed. |
| OpenGL | `Source/3rdParty/gx2gl` + CafeGLSL | OpenGL 3.3 core over GX2, GLSL compiled at runtime. Fragment outputs need `layout(location = N)`. |
| Video | `video/` | GLideN64 and RSP HLE as static plugins. |
| Audio, input, RMG-Core | `audio/`, `input/`, `rmgcore/` | |
| Front-end | `ui/`, `assets/` | |
| Packaging | `cmake/Packaging.cmake` | Produces `RMG-WiiU.rpx` and `RMG-WiiU.wuhb`. |

## Building

Requirements: Docker. Everything else runs inside the official `devkitpro/devkitppc` image.

```bash
Script/WiiU/build.sh build-wiiu          # builds everything, fetches CafeGLSL on first use
ls build-wiiu/RMG-WiiU.rpx build-wiiu/RMG-WiiU.wuhb
```

`Script/WiiU/fetch-cafeglsl.sh <dir>` pulls the prebuilt Wii U static library from the CafeGLSL project's own image.
The image is amd64 only, the script pulls it with `--platform` and only copies files out of it.

## Testing in Cemu

```bash
Script/WiiU/cemu-run.sh <file.rpx> <seconds> <out.png> '<log regex>'
```

The script serializes access with a lock, captures only the Cemu window and prints the `OSReport` log lines.
The Cemu virtual SD card (`~/Library/Application Support/Cemu/sdcard`) maps to `/vol/external01`.

## Known limitations

* **Performance on real hardware is unverified.** The mupen64plus core has no PowerPC dynarec, so the Espresso CPU
  (1.24 GHz, three cores) runs the cached interpreter. Cemu uses a JIT on a much faster host, so Cemu frame rates
  say nothing about console frame rates. Expect most games to run below full speed on hardware.
* Features that need Qt, Vulkan, netplay or dynamic loading are not part of this port.
* ROM titles stored as Shift-JIS or EUC (some Japanese releases) are shown unconverted, so they can look garbled in the
  browser, because there is no iconv on the Wii U. Western titles are unaffected.
