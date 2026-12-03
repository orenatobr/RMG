# RMG for Wii U: port notes

This directory holds the Nintendo Wii U port of [RMG](https://github.com/Rosalie241/RMG) for the
[Aroma](https://aroma.foryour.cafe/) environment. It is built on the mupen64plus core, the RSP HLE plugin and the
GLideN64 video plugin, with an RMG-Core based application and a front-end whose structure follows
[snes9xgx](https://github.com/dborth/snes9xgx) with a Nintendo 64 theme.

## Status

Games boot, show picture and read the controller under Cemu 2.6. Nothing has been run on a real console, and the core
runs the interpreter only, so expect games to be slow on hardware. See [Verification results](#verification-results).

## Verification results

Default build (no probes) from a clean checkout, Cemu 2.6 on macOS, window captures. No run in this table crashed.

| Run | Result |
| --- | --- |
| Front-end, no ROM, 30 s | Main menu renders |
| Banjo-Kazooie, 240 s | Logos and the textured 3D introduction |
| Majora's Mask, 240 s | Opening mask sequence; an earlier run with the same video code reached the Clock Town cutscene |
| Pokemon Stadium 2, 210 s, scripted Start | Title screen, then the Game Pak check: the game reads the button |
| Jet Force Gemini, 150 s | Nintendo logo and the title sequence |
| Conker's Bad Fur Day, 180 s | Legal screen and Nintendo logo; an earlier run reached the 3D introduction |
| Banjo-Tooie, 90 s | Renders, but the game says **NO CONTROLLER**: not playable |

A scripted Start also skipped the Banjo-Kazooie introduction to the language menu, in a run before the final build.
Only the introductions and first menus were observed: no level has been played through. Audio buffers reach the sound
device without drops, but nobody has listened to them. Frame rates in Cemu varied from about 2 to 60 FPS with the load
of the host machine.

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

The script serializes access with a lock, captures only the Cemu window and prints the `OSReport` log lines. Set
`SHOT_EVERY=<seconds>` to capture the window periodically as well. Two optional files on the virtual SD card, in
`wiiu/apps/RMG/`, drive a run without a human: `ui_script.txt` for the menus and `pad_script.txt` for player 1 inside a
game (format in `input/wiiu_input.hpp`).
The Cemu virtual SD card (`~/Library/Application Support/Cemu/sdcard`) maps to `/vol/external01`.

## Known limitations

* The interpreter only: the core runs without a dynarec on Wii U, and the threaded video wrapper is forced off
  (`DisplayWindowMupen64plus`), so GLideN64 draws on the emulation thread.
* **Banjo-Tooie reports no controller.** Changing the controller pak, the number of plugged controllers and the ROM
  region did not change it.
* **Texture coordinates: fast path forced.** GLideN64's accurate texture coordinate shaders sample black through gx2gl
  on this GPU, so the app sets `EnableInaccurateTextureCoordinates` before every game. The cause is not established.
* **Framebuffer emulation is off by default**, so effects that read the frame back (pause screens, motion blur and
  similar) are missing or wrong.
* **gx2gl ignores some state.** gx2gl does not map `noperspective`, `flat`, `smooth` or `centroid` to the interpolation
  registers (its compat layer strips them), and it honours cull only through the GX2 cull-only control, so GLideN64 relies
  on the default (perspective) interpolation and the cull state it sets for rect draws.
* **glTexStorage2D crashes Cemu** (SIGBUS in the test harness). GLideN64 does not call it, so the port avoids it.
* **Constant texel coordinates.** Under Cemu, `texelFetch` with a constant, non zero coordinate returns black. Dynamic
  coordinates, which GLideN64 uses, work.
* **`glBlitFramebuffer` to the TV buffer** reports `GL_INVALID_OPERATION`. The port presents with a textured draw.
* **Depth write on Wii U (pending device verification).** `enableFragmentDepthWrite` is the upstream default (1) on
  Wii U. An earlier experiment forced it to 0 because a CafeGLSL depth export was suspected to clobber colour output
  0; that suspicion was not measured, so the default was restored. Check it on the device before relying on it.
* Wii U frame presentation letterboxes into the TV buffer (4:3 or 16:9). The window height offset does not apply there.

## gx2gl patches

`cmake/Video.cmake` applies the files in `patches/` to the gx2gl submodule when the project is configured. The ones that
decide whether games show a picture:

| Patch | Problem it fixes |
| --- | --- |
| `gx2gl-loose-uniform-block.patch` | Uniform offsets are 32 bit words and were used as bytes, so only the first uniform of a shader got its value. Also the array stride, and a copy of the uniforms per draw. |
| `gx2gl-render-target-orientation.patch` | A texture that had been rendered to sampled upside down. |
| `gx2gl-mip-level-one.patch` | Mip level 1 was written past the end of the mip buffer, which corrupted the heap and crashed after a few minutes. |

## GL grid test

`gl-grid/` is a standalone application that checks gx2gl feature by feature: each cell of a grid shows the expected
colour on the left and the result on the right. It is not part of the default build. Configure the main project once
(that applies the gx2gl patches), then:

```bash
docker run --rm -v "$PWD":/rmg -v "$PWD/build-grid":/build -v "$PWD/cafeglsl-root":/cafeglsl devkitpro/devkitppc bash -c \
  'cmake -S /rmg/Source/WiiU/gl-grid -B /build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake -DGX2GL_CAFEGLSL_ROOT=/cafeglsl && cmake --build /build'
Script/WiiU/cemu-run.sh build-grid/rmg_gl_grid.rpx 30 grid.png 'grid\]'
```

The expected failures are listed at the top of `gl-grid/main.cpp`.

### Host tests

* `Script/WiiU/endian-host-test.sh check`: the endian conversion checks against the golden table (369 cases) and the
  copy-emu check (the BE branch of `rdram_copy_host_bytes` against the LE memcpy). Both must pass, and the mode fails
  when `endian_copy_emul.cpp` is missing.
* `Source/WiiU/tests/wiiu_varyings_test.cpp` (clang++ -std=c++14): the exact-interface matcher, on dumped GLideN64
  shader texts.
* `Source/WiiU/tests/run_ui_host_test.sh`: the UI host tests.
* `Source/WiiU/tests/n64_pad_test.cpp` (clang++ -std=c++14 -ISource/WiiU): the controller response bytes.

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
