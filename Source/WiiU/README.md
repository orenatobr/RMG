# RMG for Wii U: port notes

This directory holds the Nintendo Wii U port of [RMG](https://github.com/Rosalie241/RMG) for the
[Aroma](https://aroma.foryour.cafe/) environment. It is built on the mupen64plus core, the RSP HLE plugin and the
GLideN64 video plugin, with an RMG-Core based application and a front-end whose structure follows
[snes9xgx](https://github.com/dborth/snes9xgx) with a Nintendo 64 theme.

## Status

Development preview: **games do not show a picture yet.** See [Verification results](#verification-results).

## Verification results

Default build (no probes) of `main`, Cemu 2.6 on macOS, window captures:

| Run | Result |
| --- | --- |
| Front-end, no ROM, 30 s | Main menu renders correctly |
| Banjo-Kazooie, 75 s and 300 s | Black game area |
| Majora's Mask, 75 s | Flat white rectangle |
| Majora's Mask, 300 s | Flat navy rectangle |
| Pokemon Stadium 2, 75 s | Black game area |
| Jet Force Gemini | Not run on the default build (the probe build presented no frame in 300 s) |

The ROMs load, the core processes display lists and no shader link failure is reported, but no recognisable game
picture has been observed. The fill colours have not been compared with the RDP fill colour of those frames. Audio and
input inside a game, and any run on a real console, are unverified.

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

* The interpreter only: the core runs without a dynarec on Wii U, and the threaded video wrapper is forced off
  (`DisplayWindowMupen64plus`), so GLideN64 draws on the emulation thread.
* **Uniform declaration order (workaround).** The GX2 uniform block used by GLideN64's combiner programs delivers vec4
  uniforms that follow a vec2 wrongly when they are declared in the source order.
  `sortUniformDeclarations` (glsl_WiiUVaryings.h) moves the top-level `uniform` declarations of the vertex and fragment
  texts of every combiner program to a block sorted by size, before the interface match. It skips comments, strings and
  `#if` blocks, and leaves a declaration that does not end on its line untouched. The root cause is not established: it
  appears in gx2gl's uniform block handling, but reading the block offsets as 32 bit words there did not change the
  result.
* **gx2gl ignores some state.** gx2gl does not map `noperspective`, `flat`, `smooth` or `centroid` to the interpolation
  registers (its compat layer strips them), and it honours cull only through the GX2 cull-only control, so GLideN64 relies
  on the default (perspective) interpolation and the cull state it sets for rect draws.
* **glTexStorage2D crashes Cemu** (SIGBUS in the test harness). GLideN64 does not call it, so the port avoids it.
* **Depth write on Wii U (pending device verification).** `enableFragmentDepthWrite` is the upstream default (1) on
  Wii U. An earlier experiment forced it to 0 because a CafeGLSL depth export was suspected to clobber colour output
  0; that suspicion was not measured, so the default was restored. Check it on the device before relying on it.
* Wii U frame presentation letterboxes into the TV buffer (4:3 or 16:9). The window height offset does not apply there.

### Host tests

* `Script/WiiU/endian-host-test.sh check`: the endian conversion checks against the golden table (369 cases) and the
  copy-emu check (the BE branch of `rdram_copy_host_bytes` against the LE memcpy). Both must pass, and the mode fails
  when `endian_copy_emul.cpp` is missing.
* `Source/WiiU/tests/wiiu_varyings_test.cpp` (clang++ -std=c++14): the exact-interface matcher and the uniform
  declaration sort, on the program 39 texts and a rect vertex shader.
* `Source/WiiU/tests/run_ui_host_test.sh`: the UI host tests.

### Probes (developer, opt-in)

The Wii U probes are off in every normal build. To build them, configure with `-DRMG_WIIU_PROBES=ON` (see
`Script/WiiU/build.sh` and `CMAKE_EXTRA_ARGS`). They read marker files from `/vol/external01/wiiu/apps/RMG/`
(the Cemu SD card), so a default build has no marker reads and no probe code. The probe sources are
`wiiu_probe.cpp` and `wiiu_probe.h` (the hooks), and `wiiu_probe_off.h` (the no-op macros for every other build).
Probe results are diagnostic only; do not measure performance or ship with probes on.

* **Performance on real hardware is unverified.** The mupen64plus core has no PowerPC dynarec, so the Espresso CPU
  (1.24 GHz, three cores) runs the cached interpreter. Cemu uses a JIT on a much faster host, so Cemu frame rates
  say nothing about console frame rates. Expect most games to run below full speed on hardware.
* Features that need Qt, Vulkan, netplay or dynamic loading are not part of this port.
* ROM titles stored as Shift-JIS or EUC (some Japanese releases) are shown unconverted, so they can look garbled in the
  browser, because there is no iconv on the Wii U. Western titles are unaffected.
