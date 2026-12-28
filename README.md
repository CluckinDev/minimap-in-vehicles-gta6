# Minimap in Vehicles Only

**No minimap on foot. It comes back when you get in a vehicle.**

A single-player mod for GTA VI on PC.

<!-- Screenshots go here -->

Look at the city, not at the corner of the screen. The mod uses the game's own way of turning the minimap off, so nothing is drawn on top and your settings are not changed.

## Features

- On foot: hidden. In any vehicle: your usual minimap setting.
- One switch in PengVIn's menu, **Hide Minimap on Foot**.
- Does not need VISE.

## Requirements

- GTA VI **1.0.2.1**. Other versions are not supported.
- Linux with **PengVIn**.

## Install

### Linux (PengVIn)

1. Download `minimap-in-vehicles-0.3.0-pengvin.zip` from the **Releases** page.
2. Extract the `minimap_voiture` folder into PengVIn's `mods` folder, usually `~/.local/share/PengVIn/mods`.
3. Turn on Minimap in Vehicles Only in PengVIn, then restart the game.

### Windows

Not supported for now. Part of this mod is a native Linux module, and it would need a Windows version of that module.

## Build from source

`./build.sh` compiles the small native module with any C compiler and puts the archives in `dist/`.

## Make it yours

Fork it, take it apart, fix what bothers you, or use it as the starting point for your own mod. You do not need to ask. The licence only asks that you keep the credits and share your version's source under the same terms.

## Credits

- PengVIn (GPL-3.0): `pengvin_mod.h`, the mod interface

Vibe-coded with Claude, tested in the game by hand.

## Licence

[GPL-3.0-or-later](LICENSE).

This is an unofficial fan project, not affiliated with Rockstar Games or Take-Two Interactive. It contains no game files.
