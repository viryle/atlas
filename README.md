# Atlas — Interactive Parchment Map for Skyrim SE / AE

**Atlas** is a lightweight, performance-friendly 2D interactive parchment map mod for **The Elder Scrolls V: Skyrim (SE 1.5.97 / AE 1.6+)** built with **CommonLibSSE-NG** and **Prisma UI**.

## Features
- **Aged Parchment & Leather-Bound Folio UI:** Full-bleed illustrated parchment map with a collapsible right-hand Journal folio (`J` + leather bookmark pull-tab) and a slim Skyrim-native bottom keybind bar.
- **Active Quest Sidebar:** Click any quest to pan straight to its target marker and toggle tracking with crimson diamond checkboxes.
- **Unified 15-Icon Location Filters:** Filter all 15 Skyrim marker categories using a compact monochrome icon grid, plus Discovered / Cleared / Unexplored state filters.
- **Lore-Friendly Exploration:** `Unexplored` strictly displays locations learned through rumors, books, war maps, or quests (`kVisible && !kCanTravelTo`)—never spoiling hidden markers (`bShowHiddenMarkers = false` by default in `Atlas.ini`).
- **Multiple Named Custom Waypoints:** Right-click anywhere to drop and name color-coded wax-seal pins (persisted per character in `Atlas_Pins.json`) and switch your active compass target anytime.
- **World & Local Map Toggle (`L`):** Single-tier city plans for open cities (e.g. Whiterun), with automatic **Floor Layers** (`[ / ]`) detected only for stacked multi-floor interior dungeons.
- **Zero Gameplay FPS Cost:** View stays hidden & paused while closed; live game data is collected in C++ only when opening the map.

## Requirements
- **SKSE64** (matching your Skyrim SE/AE version)
- **Address Library for SKSE Plugins**
- **Prisma UI**

## Installation (MO2 / Vortex)
1. Download the compiled **`Atlas-SkyrimSE-AE.zip`** from the latest successful run under the **Actions** tab.
2. Install the archive in **Mod Organizer 2** or **Vortex** like any normal mod.
3. Optional: tweak hotkeys or settings in `SKSE/Plugins/Atlas.ini`.

## Controls
| Key | Action |
|---|---|
| `M` | Open / Close Atlas (also intercepts vanilla Map menu by default) |
| `Tab` / `Esc` | Close Atlas |
| `J` | Collapse / Expand right-hand Journal folio |
| `L` | Toggle World / Local Map |
| `[` / `]` | Step floors up / down (multi-floor interior dungeons only) |
| `LMB` | Select location / Drag to pan |
| `RMB` | Drop & name a custom wax-seal pin |
| `E` | Fast Travel to selected discovered location |
| `Scroll` | Zoom in / out |

## Building Locally (Windows)
Requires **Visual Studio 2022** (C++ desktop workload), **CMake 3.21+**, **Ninja**, and **vcpkg** (`VCPKG_ROOT` set):
```powershell
cmake --preset build-release-msvc
cmake --build --preset release-msvc
```
