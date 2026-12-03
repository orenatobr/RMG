# RMG Wii U UI (rmg_ui)

Status: used by the application. The front-end, the in-game menu and the save and load state screens were captured in
Cemu without crashes.

## Compared with snes9xgx

The structure follows the menus of [snes9xgx](https://github.com/dborth/snes9xgx) (`source/menu/menu.cpp`), with a
Nintendo 64 theme.

| snes9xgx | Here |
| --- | --- |
| Main menu: Choose Game, Settings, Exit | Choose Game, Game Settings, Settings, Credits, Exit |
| Game browser with a preview panel | Game browser with a preview panel |
| In-game menu over the frozen frame: Saves, Game Settings, Reset, Main Menu, Close | Resume, Reset Game, Save State, Load State, Game Settings, Exit to Menu, over the frozen frame |
| Save list with load and save | Four slots to save and load; a slot is used when its state file exists |
| Game settings: Mappings, Video, Emulation, Cheats, Screenshot | Video, Audio, Input (button mapping) and Menu tabs |
| Settings: Storage, Menu, Network, Credits | Menu tab (accent colour, sounds, reduced motion) and Credits |

Not implemented: favourites, a cheats screen, per game settings, screenshots (save slots show a placeholder image),
deleting saves, storage and network settings.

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

- Save slot thumbnails are a placeholder, no picture of the saved moment is stored.
- Some gx2gl "attribute references invalid buffer" warnings appear on some frames.
