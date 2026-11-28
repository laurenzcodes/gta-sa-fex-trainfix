# FEXTrainFix — GTA San Andreas on ARM (Proton / FEX)

Fixes a **black screen at the end of the intro cutscene** (and other hangs involving trains) and a **barber shop haircut that never finishes** (and other scripts waiting on mission audio) when you play GTA San Andreas **1.0 US** on an ARM device through Proton ARM64 / FEX.

## Who needs this

You need this if you play GTA SA 1.0 US (for example a downgraded Steam copy, with or without mods) on an ARM64 Linux device through Proton, and the game hangs on a black screen when the intro cutscene ends, or a scripted scene such as a haircut freezes while time and music keep going.

On a normal x86 PC you don't need it. Installing it there is harmless; it changes nothing that matters.

## Install

1. You need an ASI loader. Most modpacks already have one (Silent's ASI Loader, often as `vorbisFile.dll`).
2. Download `FEXTrainFix.asi` from the [latest release](https://github.com/laurenzcodes/gta-sa-fex-trainfix/releases/latest) and copy it into the game's `scripts` folder (or the game folder).
3. Remove `FEX_X87REDUCEDPRECISION=0` from your launch options if you added it as a workaround. You no longer need it, and removing it gets your frame rate back.

## What causes the hang

GTA SA's train code finds the track segment a train is on by searching for two nodes whose distances surround the train's position. The game runs the x87 floating-point unit in single precision (Direct3D 9 sets this), so on real hardware every node distance is rounded to `float`.

FEX's fast "reduced precision" x87 mode (the Proton ARM64 default) ignores that setting. The same node distance then ends up as a `double` in one comparison and a `float` in the next. If the train lands in the tiny gap between the two values, it belongs to no segment, and the game searches the track forever.

This plugin rounds those node distances to `float` (17 spots in the train code, 0x6F5000–0x6FA000), exactly as real hardware does.

## Second fix: mission audio loading the wrong sound

The same precision difference breaks the lookup that turns a script audio ID into a sound bank: `bank = floor((id - 2000) * 0.005f) + 147`. On real hardware the product is rounded to `float` and lands exactly on a whole number. Under FEX's fast mode it stays slightly below, for example `11.99999973` for ID 4400, so the game loads the bank before the right one. That affects every ID that is an exact multiple of 200 past 2000.

Visible symptom: at the barber shop the haircut never finishes. The game loads a looping sound instead of the one-shot clipper sound, and the barber script waits forever for it to end. Mission dialogue and other script sounds with these IDs are affected the same way.

The plugin replaces the float calculation with the integer division it stands for, `(id - 2000) / 200`, which gives the same result as real hardware for every valid ID.

## Safety

- Each fix only patches if its spots contain the original 1.0 US bytes. On any other version, or if something else already patched them, that fix does nothing.
- It patches only memory, never the exe file.
- It has no imports and no configuration file.

## Build from source

`src/build.sh` builds it with `clang` and `lld` alone; no Windows SDK is needed.

## License

MIT, see `LICENSE`.
