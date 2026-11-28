# FEXTrainFix — GTA San Andreas on ARM (Proton / FEX)

Fixes a **black screen at the end of the intro cutscene** (and other hangs involving trains) when you play GTA San Andreas **1.0 US** on an ARM device through Proton ARM64 / FEX.

## Who needs this

You need this if you play GTA SA 1.0 US (for example a downgraded Steam copy, with or without mods) on an ARM64 Linux device through Proton, and the game hangs on a black screen when the intro cutscene ends, while the game keeps running.

On a normal x86 PC you don't need it. Installing it there is harmless; it changes nothing that matters.

## Install

1. You need an ASI loader. Most modpacks already have one (Silent's ASI Loader, often as `vorbisFile.dll`).
2. Download `FEXTrainFix.asi` from the [latest release](https://github.com/laurenzcodes/gta-sa-fex-trainfix/releases/latest) and copy it into the game's `scripts` folder (or the game folder).
3. Remove `FEX_X87REDUCEDPRECISION=0` from your launch options if you added it as a workaround. You no longer need it, and removing it gets your frame rate back.

## What causes the hang

GTA SA's train code finds the track segment a train is on by searching for two nodes whose distances surround the train's position. The game runs the x87 floating-point unit in single precision (Direct3D 9 sets this), so on real hardware every node distance is rounded to `float`.

FEX's fast "reduced precision" x87 mode (the Proton ARM64 default) ignores that setting. The same node distance then ends up as a `double` in one comparison and a `float` in the next. If the train lands in the tiny gap between the two values, it belongs to no segment, and the game searches the track forever.

This plugin rounds those node distances to `float` (17 spots in the train code, 0x6F5000–0x6FA000), exactly as real hardware does.

## Safety

- It only patches if all 17 spots contain the original 1.0 US bytes. On any other version, or if something else already patched them, it does nothing.
- It patches only memory, never the exe file.
- It has no imports and no configuration file.

## Build from source

`src/build.sh` builds it with `clang` and `lld` alone; no Windows SDK is needed.

## License

MIT, see `LICENSE`.
