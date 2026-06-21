# Travelling Load Pause

![Travelling Load Pause](img/SliceOfLife.png)

Automatically pauses Kenshi when the vanilla **Loading…** bar appears while you travel across the map (zone streaming). Restores your previous game speed when loading finishes.

**[Subscribe on Steam Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3748899747)**

## Requirements

- **Kenshi** (Steam)
- **[RE_Kenshi](https://www.nexusmods.com/kenshi/mods/847)** — install from Nexus or [GitHub releases](https://github.com/BFrizzleFoShizzle/RE_Kenshi/releases)
- Launch via **`RE_Kenshi.exe`**, not the normal Steam Play button

No compiler or build tools needed for players — the plugin DLL is included in the Workshop item.

## Install

1. Install RE_Kenshi (one-time).
2. Subscribe on [Steam Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3748899747).
3. Enable **Travelling Load Pause** in the mod launcher.
4. Launch via **RE_Kenshi.exe**.

## Enable / disable

Edit `mods/TravellingLoadPause/mod-config.json`:

| Key | Default | Description |
|-----|---------|-------------|
| `enabled` | `true` | Master switch |
| `pause_on_travelling_load` | `true` | Pause during travelling zone loads |
| `restore_previous_speed` | `true` | Restore speed after load |
| `show_notifications` | `false` | In-game pause/resume messages |
| `debug_log` | `false` | Extra lines in `RE_Kenshi_log.txt` |

Set `"enabled": false` to turn the mod off without unsubscribing.

## What it does NOT pause

- Loading a save game
- Inventory, trade, or other UI pauses

## Repository layout

| Path | Description |
|------|-------------|
| [`TravellingLoadPause/`](TravellingLoadPause/) | Standalone RE_Kenshi plugin (source + config) |
| [`img/`](img/) | Thumbnail / preview art |

Part of the SliceOfLife mod family — this repo ships the standalone travelling-load pause only.
