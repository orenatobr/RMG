# RMG Wii U UI (rmg_ui)

Status: partial. The browser, main menu, controls, toast, credits and settings Audio/Input tabs were
captured in Cemu. The settings Video/Menu tabs, the in-game menu and the save/load slot screen crash
Cemu (see Known issues). Treat this library as work in progress.

## Integration

1. Create the GL context with `GX2GL_CreateContext()`, then `rmg_ui::App app(host, settings, roms);`.
2. Call `app.init(pixelWidth, pixelHeight)` with the framebuffer size. Call `setFramebufferSize` on change.
3. Each frame call `app.frame(inputState, dt)`. `InputState` buttons use `rmg_ui::Button` bits. Touch
   coordinates are on the 1280x720 canvas.
4. `UiHost` receives `onLaunchRom`, `onResume`, `onReset`, `onSaveState`, `onLoadState`, `onCloseGame`,
   `onExit`, and optional `onUiSound`. After `onLaunchRom`, call `app.openInGameMenu()` when emulation starts.
5. `SettingsStore` is backed by RMG-Core settings. `MemorySettingsStore` is the in-memory version.
6. `RomSource::list(dir)` returns raw directory entries from the SD card.

## GL state

`App::frame` resets the state it uses: framebuffer 0, viewport, scissor, depth, cull and stencil off,
color mask on, blend `SRC_ALPHA / ONE_MINUS_SRC_ALPHA`, its shader program, VAO, VBO, IBO, texture unit 0
bound to the font atlas. It does not restore the emulator's state afterwards.

## Overlay over a running game

`app.setOverlay(true)` (or `app.openInGameMenu()`) means a game is running. Call `app.frame()` after
drawing the game frame into the default framebuffer and before `GX2GL_Present()`.

- `openInGameMenu()` copies the default framebuffer once into a texture (the snapshot). Every overlay
  frame then redraws that copy, dims it with the scrim and draws the menu, so the scrim never stacks.
- With no menu open and no dialog, `frame()` draws only toasts and otherwise leaves the game frame
  untouched. With no menu and no toast, it returns without any GL work.
- `resumeGame()` closes the menu and frees the snapshot. `returnToMainMenu()` and `setOverlay(false)`
  also free it.

## Build and test

- Device: `CAFEGLSL_ROOT=... Script/WiiU/build.sh <build-dir> rmg_ui_demo`.
- Host tests (GL-free parts): `Source/WiiU/tests/run_ui_host_test.sh`.
- Assets: `python3 Source/WiiU/assets/tools/make_assets.py`, `python3 Source/WiiU/assets/tools/bake_font.py`.
- Demo script: `<sd>/rmg/ui_test/script.txt`, lines `<seconds> tap|touch|goto|log ...`.

## Known issues

- Intermittent gx2gl crash: `Unsupported vertex format` (attribute decode in the CafeGLSL emitter, format
  numbers vary between runs) followed by `signal 5`. Reproduced on the in-game overlay (`goto ingame`,
  also with the overlay off) and the save/load slot screen (`goto save`). The settings tabs and the main
  menu render on most runs. The renderer uses one fixed layout (vec2 pos, vec2 uv, vec4 color, all
  GL_FLOAT, one VBO re-uploaded per flush). Not root-caused.
- `glBufferSubData` on the renderer VBO gave the same crash, so the renderer uses `glBufferData` per flush.
- Some gx2gl "attribute references invalid buffer" warnings appear on some frames.
