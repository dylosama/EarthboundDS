# EB Thor

A dual-screen, widescreen runtime for EarthBound (USA), aimed at the AYN Thor.

**No game content is included.** You supply your own ROM; names, fonts, sprites
and maps are read from it at runtime, and patches are applied in memory only.

## What works
- Game runs on an embedded SNES core (LakeSnes, MIT) with battery saves.
- Widescreen: 400x224 (16:9). The renderer draws 72 extra columns per side and
  the game's map loader is patched at runtime to fill them. Toggle: `setWidescreen`.
- Bottom screen (412x360, 3x on the Thor's lower panel):
  - Party: animated walking sprites, HP/PP, stats, inventory, money, next objective.
  - Adventure: chaptered main/side objectives; some tick automatically.
  - Stats: play time, story/side/melody progress, item list, enemy list.
- Android app: picks the ROM once, shows the companion on a second display if
  the system exposes one, otherwise side by side on one screen.

## Not done yet
See the status notes in the project conversation: battle screen, map tab,
120 fps interpolation, enemy tracking, flag-based auto-tracking.

## Build
Desktop (needs SDL2 for the windowed frontend; the headless tool needs nothing):

    cmake -S . -B build -G Ninja && ninja -C build
    ./build/ebthor path/to/rom.sfc

Android:

    cd android && echo "sdk.dir=/path/to/android-sdk" > local.properties
    gradle assembleDebug

## Controls on the handheld
Face buttons by position (bottom = B, right = A), L1/R1 = L/R.
L2/R2 switch companion tabs, right stick scrolls, stick clicks page within a tab.
Touch works everywhere on the bottom screen.

## Layout
- `third_party/lakesnes` core, with small additions (wide rendering, debug hooks)
- `src/engine` engine, runtime patches, companion UI, guide, tracker
- `src/platform` desktop frontend, `android/` app, `tools/` dev tools
