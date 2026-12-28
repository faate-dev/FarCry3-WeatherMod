# Far Cry 3 - Weather Mod v1.0 (Source Code)

Public source code, build scripts, default INI configurations, and technical documentation for **Far Cry 3 - Weather Mod v1.0** (DX11 v1.06).

**Download the ready-to-play mod on NexusMods:** [Far Cry 3 - Weather Mod](https://www.nexusmods.com/farcry3/mods/497)

This repository exists for full transparency and reproducible builds (including manual security review on NexusMods). **No copyrighted Ubisoft game files (`FC3_d3d11.dll`, `patch.dat`, `patch.fat`, `farcry3*.exe`) and no compiled third-party binaries (`dxgi.dll`) are hosted in this repository.**

## What Is Included

```text
.
├── addons/
│   ├── 1_Weather/       FC3_WeatherControl_Addon.cpp + WeatherMod.ini
│   ├── 2_Graphics/      FC3_Graphics_Addon.cpp       + GraphicsMod.ini
│   ├── 3_FOV/           FC3_FOV_Addon.cpp            + WeaponFovMod.ini
│   ├── 4_Mouse/         FC3_Mouse_Addon.cpp          + MouseMod.ini
│   ├── 5_Controller/    FC3_ControllerControl_Addon.cpp + ControllerMod.ini
│   ├── 6_HUD/           FC3_HUD_Addon.cpp            + HudMod.ini
│   └── 7_Trainer/       FC3_Trainer_Addon.cpp
├── config/
│   └── ReShade.ini      Default overlay config (KeyOverlay=K, screenshot disabled)
├── engine_patch/
│   └── build_weather_dll.py   Deterministic .wmod PE patcher for vanilla FC3_d3d11.dll
├── tools/
│   └── 4GB_LAA_Patcher/ FC3_4GB_LAA_Patcher.bat + README_4GB_LAA.txt
├── docs/                Full user READMEs and TECHNICAL_CHANGELOG_v1.0.txt
└── build_all_addons.bat One-click MinGW32 build script for all 7 add-ons
```

## Building the 7 ReShade Add-ons (32-bit x86)

### Prerequisites
1. **32-bit MinGW-w64 / w64devkit (`i686` `g++`)** in your `PATH` (tested with GCC / MinGW32 C++17).
2. **ReShade SDK headers** (`include/reshade.hpp` and sibling headers) from [crosire/reshade](https://github.com/crosire/reshade) (tag `v5.9.2` or newer).
3. **Dear ImGui headers** (`imgui.h`) from [ocornut/imgui](https://github.com/ocornut/imgui) (tag `v1.89.7-docking` or compatible version matching ReShade).

### Build Steps
Place the headers at `deps/reshade/include` and `deps/imgui`, then run:

```bat
build_all_addons.bat
```

Or pass custom paths directly:

```bat
build_all_addons.bat "C:\path\to\reshade\include" "C:\path\to\imgui" "build"
```

Every add-on compiles as a standalone 32-bit DLL with static libgcc/libstdc++:

```bat
g++ -m32 -O2 -std=c++17 -shared -Wall -Wextra -s -static-libgcc -static-libstdc++ ^
    -isystem "deps\reshade\include" -isystem "deps\imgui" ^
    "addons\1_Weather\FC3_WeatherControl_Addon.cpp" -o "build\FC3_WM_1_Weather.addon"
```

Output `.addon` files are written to `build/` (`FC3_WM_1_Weather.addon` through `FC3_WM_7_Trainer.addon`).

## Rebuilding the `FC3_d3d11.dll` Engine Patch (`.wmod`)

Provide your own legal vanilla **Far Cry 3 DX11 v1.06** `FC3_d3d11.dll` and run:

```bat
python engine_patch\build_weather_dll.py "C:\path\to\vanilla\FC3_d3d11.dll" "build\FC3_d3d11.dll"
```

The script appends the `.wmod` section (ASLR-safe relative addressing), applies the weather timer/persistence/audio fixes documented in `docs/TECHNICAL_CHANGELOG_v1.0.txt`, clears the stale Authenticode directory, and recalculates the PE checksum.

## Optional Tool: 4GB LAA Patcher

`tools/4GB_LAA_Patcher/FC3_4GB_LAA_Patcher.bat` is a plain-text Windows Batch + PowerShell script (zero external binaries) that sets the `IMAGE_FILE_LARGE_ADDRESS_AWARE` (`0x0020`) bit on `farcry3_d3d11.exe` / `farcry3.exe` with SHA-256 verified `.bak` backup and 1-click restore. It was removed from the NexusMods ZIP archives to avoid automated antivirus false positives from `powershell -ExecutionPolicy Bypass`.

Alternatively, players can use the official Large Address Aware tool from TechPowerUp.

## Why Compiled `.addon` Files Trigger Antivirus Warnings

The add-ons are unsigned 32-bit C++ DLLs that use standard Windows APIs (`GetModuleHandleA`, `VirtualProtect`, `InterlockedExchange`) to hook Far Cry 3 DX11 v1.06 memory inside the game process. Unsigned MinGW32 binaries using `VirtualProtect` are commonly flagged by heuristic scanners as false positives. All source code is provided here for inspection and independent compilation.

## Credits & Inspiration

- **ReShade** by Patrick Mours (crosire) ([reshade.me](https://reshade.me)), BSD 3-Clause License
- **Dear ImGui** by Omar Cornut ([ocornut/imgui](https://github.com/ocornut/imgui)), MIT License
- Community mods that inspired features and ideas: FC3 Reborn, Far Cry 3 Redux, Ziggy's Mod, Swartz Mod & More Rain Mod, Reset Outposts Anytime, Toggle HUD and Disable Flashing Objects, FC3 No-HUD / No-Effects Fix, Better HBAO, Better Sights / Muni Ja Mod, No Right Arm DLC Tattoo, and Wingsuit Anytime.

## License

Mod source code and scripts are released under the **MIT License** (see `LICENSE`).
