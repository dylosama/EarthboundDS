# Handoff: continue EB Thor on the computer with the Thor attached

The work so far was done in a cloud session that could not reach the device.
Read `README.md` first. No game content is in this repo and none may be added:
everything is read from the user's own ROM at runtime. The ROM is not here; the
user has it on this computer or on the Thor.

## First job: install and observe on the device
1. `adb devices` to confirm the Thor is visible (ask the user to enable USB debugging if not).
2. `adb install -r ebthor-debug.apk` (package `com.ebthor.app`).
3. The app asks for the ROM on first launch. If the ROM is on this computer, `adb push` it to the device's Download folder first.
4. Launch it, then collect `adb logcat -d -s ebthor AndroidRuntime` and
   `adb shell dumpsys display` (how the Thor exposes its lower panel), and take
   screenshots of both displays with `adb shell screencap -d <displayId>`.

Nothing has ever run on a real device. Check and report each of these:
- Does the companion UI appear on the lower panel? The app uses `android.app.Presentation`
  on the first non-default, non-private display (`MainActivity.attachBottom`). If the Thor
  does not expose the panel that way it falls back to side by side on the top screen;
  fix the display selection if so.
- Does the game fill the top screen in 16:9 and look sharp? (`jni_main.cpp` presents a
  4x nearest-neighbour buffer and lets the compositor scale.)
- Is audio clean? (AAudio, non-blocking writes, sleep-based frame pacing in `loop()`.)
- Do buttons, d-pad and stick work, and does touch work on the companion tabs?
  Mapping is by position: bottom face button = SNES B, right = SNES A; L2/R2 switch tabs.

Fix what is broken, rebuild if an Android SDK/NDK is available (`cd android`, set `sdk.dir`
in `local.properties`, `gradle assembleDebug`; NDK 26.3.11579264, AGP 8.7.3, compileSdk 34),
reinstall and re-check.

## After that, in this order
1. Battle screen: when a battle starts, switch the bottom screen to touch battle commands
   plus party HP/PP, and hide the command menu and HP boxes on the top screen while keeping
   battle text. Needs the battle and window state located in RAM first; this also lets the
   enemy list in the Stats tab fill in (`Tracker::enemiesSeen` is never set yet).
2. Map tab drawn from the ROM's map data, showing the player's position (WRAM $9877/$987B)
   and markers for guide objectives, including indoor areas.
3. 120 fps option by interpolating scroll and sprite positions between 60 Hz game ticks.
4. Verify the guide text in `src/engine/guide.cpp` against real play; it was written from memory.

## Known unverified areas
Sprites in the right-hand widescreen margin; widescreen in battles, menus and fixed
cutscenes; the SDL desktop frontend (`src/platform/sdl_main.cpp`), never compiled.

## Dev tools
`tools/headless.cpp` (scripted runs and screenshots), `tools/trace.cpp` (find which code
writes a RAM/VRAM range), `tools/dis65816.py` (disassembler).
