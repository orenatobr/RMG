# RMG-Core on Wii U (static port)

RMG-Core (`Source/RMG-Core`) is built as the static library `rmg_core` for Wii U (see `Source/WiiU/cmake/RmgCore.cmake`).
Nothing is loaded with `dlopen`: the core and every plugin are linked into the executable and registered by name.

## Library registry (`wiiu_registry.h`)

A library is a NULL terminated table of `{name, address}` entries, the same layout the core's osal uses for
`osal_dynlib_getproc`. The frontend registers each table under the file name RMG-Core uses for it:

```c
wiiu_register_library("mupen64plus.so", wiiu_core_symbols);          /* generated core API table */
wiiu_register_library("mupen64plus-video-GLideN64.so", gfx_table);
wiiu_register_library("mupen64plus-rsp-hle.so", rsp_table);
wiiu_register_library("RMG-Audio.so", wiiu_rmg_audio_table);
wiiu_register_library("RMG-Input.so", wiiu_rmg_input_table);
```

- `bool wiiu_register_library(name, table)`: name is a base name (no `/` or `\`, at most 63 characters), at most
  16 libraries, registering a name again replaces its table. Call it before `CoreInit()`.
- `CoreOpenLibrary(path)` maps `path.filename()` to the registry, so only registered names can ever be loaded.
- `wiiu_core_symbols` is generated at configure time from `mupen64plus-core/src/api/api_export.ver`, so the table
  always matches what the core exports, including `PluginGetVersion`, which plugins call through the core handle.
- The core library is registered as `mupen64plus.so`, `CoreInit()` looks it up under that name.

## Directory layout (`Directories.cpp`)

Everything lives under the SD card, `/vol/external01/wiiu/apps/RMG` (the root is `RMG_WIIU_ROOT`):

```
Config/      mupen64plus.cfg, Cheats-User, input_script.txt (optional, see Source/WiiU/input)
Data/        Save/Game, Save/State, Screenshots
Cache/
Core/        (unused, the core is registered, not loaded from disk)
Plugin/      (unused, plugins are registered, see CoreGetAllPlugins in Plugins.cpp)
Share/
```

ROMs are opened by path, the harness uses `rmg/roms/*.z64` on the SD card. `/vol/external01` is the SD card on
Wii U and in Cemu (`~/Library/Application Support/Cemu/sdcard`).

## Feature status

| Feature | Status on Wii U |
|---|---|
| Core, plugin loading, ROM open, emulation, save data | Works (boot test: 600 VI, clean shutdown) |
| Plugin discovery | Uses the registry instead of the plugin directory |
| Netplay | Disabled (`NETPLAY` is not defined, `CoreInitNetplay()` is a stub that fails) |
| Zip and 7z ROMs | Compiled (minizip and the lzma SDK), not exercised on hardware |
| Japanese ROM titles (Shift_JIS, EUC-JP) | Not converted: newlib has no iconv, strings pass through unchanged and look garbled |
| Portable install, `$HOME` and XDG paths | Not used on Wii U, all paths are under the SD root |
| ROM database (`mupen64plus.ini`) | Not shipped, the core logs "Unable to open rom database file" (harmless) |
| Video capture backend | Dummy (no SDL video capture on Wii U) |

## Building and running

- Build: `CAFEGLSL_ROOT=<dir> Script/WiiU/build.sh <build-dir> rmg_rmgcore_boot`
- Test targets: `rmg_rmgcore_boot` (RMG-Core boot), `rmg_input_script_test`, `rmg_audio_plugin_test`.
- The static core needs `m64p_core` linked into the final executable only (its PUBLIC `M64P_CORE_PROTOTYPES`
  would clash with the C++ RMG-Core API), `rmg_core` links only `z`.
- The lzma SDK is compiled into `rmg_core` (not as its own subdirectory) because that CMakeLists forces `-fPIC`,
  which `elf2rpl` rejects (`R_PPC_PLTREL24` / `R_PPC_LOCAL24PC`).
