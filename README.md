# Earthbound DS

A dual-screen way to play EarthBound (USA) on the AYN Thor: the game on the top
screen in widescreen, and a touch companion on the bottom screen that helps a
first-time player find their way without spoiling the story.

**No game content is included.** You supply your own legally dumped ROM. Names,
fonts, sprites, maps and text are read from it at runtime, and every change to the
game is a patch applied in memory only.

Status: **beta 0.1**.

[<img src="https://raw.githubusercontent.com/ImranR98/Obtainium/main/assets/graphics/badge_obtainium.png"
      alt="Get it on Obtainium" height="54">](https://apps.obtainium.imranr.dev/redirect?r=obtainium://add/https://github.com/dylosama/EarthboundDS)

Add it to [Obtainium](https://github.com/ImranR98/Obtainium) on the Thor and new
versions arrive as updates: tap the badge there, or add
`https://github.com/dylosama/EarthboundDS` in Obtainium by hand.

## Which ROM?

Only one exact ROM works: **EarthBound (USA)** for the SNES, unmodified.

| | |
|---|---|
| Size | 3,145,728 bytes (3 MB) |
| CRC32 | `dc9bb451` |
| MD5 | `a864b2e5c141d2dec1c4cbed75a42a85` |
| SHA-1 | `d67a8ef36ef616bc39306aa1b486e1bd3047815a` |

A ROM with a 512-byte copier header (3,146,240 bytes) works too; the app skips the
header. The `.sfc` and `.smc` extensions are both fine.

These are refused, with a message saying why:

- **Mother 2 (Japan):** the same game, but its code and text are laid out
  differently, and every patch and reader here is made for the US release.
- **European or other copies:** EarthBound had no PAL SNES release; anything sold
  as one is a modified ROM.
- **ROM hacks and translations**, including Mother 2 fan translations: they move the
  code the app patches.

The checksums above are of the ROM without a header. The app checks the ROM before
anything is loaded, so a wrong file never touches your saves.

## What it does

**Top screen**
- Widescreen 400x224 (16:9): the map loader is patched to fill the wider view.
- Smooth scrolling: the camera glides between pixels while you walk (the original
  steps 1 or 2 pixels at a time), and the one-frame scroll hitch when walking right
  or down is gone. Steady 60 fps, scaled by the GPU.

**Bottom screen**
- **Party**: animated sprites (Ness wears his pajamas on the first night), HP/PP,
  stats, goods, money and the current goal.
- **Goods**: every member's items with icons, the game's own descriptions, and how
  each piece of gear compares with what that member wears now. Tap an item to **Use**,
  **Give** or **Drop** it, or to equip gear; the game does it, and only its message
  shows on the top screen.
- **Map**: an automatically drawn map of everywhere you have been, with your
  position and where your missions lead. Drag to pan, pinch to zoom. With **Map fog**
  off (Settings), the whole world shows from the start. Once Ness knows Teleport, **Travel** picks a
  town and the game teleports the party there.
- **Adventure**: spoiler-free main and side missions that follow the story, with
  "New mission!" pop-ups and optional hints for the tricky ones, and an **album** of
  the photos taken on your journey.
- **Stats**: play time, completion, items found and an enemy compendium (tap an
  enemy you have met for its stats, possible drop and how often you have fought it).
- **Settings**: smooth scrolling, widescreen, touch battles, touch menus, map fog and more; a
  drawing of the Thor with every control labelled; cheats; RetroAchievements; and
  **save import** (carry on from a cartridge or emulator: pick its `.srm` battery
  save and the game restarts at its file select; the save it replaces is kept as a
  backup).

**Touch everywhere**
- **Naming**: an EarthBound-styled touch keyboard replaces the game's own; OK keeps
  the canon name.
- **Battles**: enemies, rolling HP/PP for the party and big command buttons; the
  game's command window is hidden on the top screen while the bottom one shows it.
  Tap the lit **Auto Fight** button again to take back control.
- **Menus**: every game menu (Goods, Equip, Who?, shops, battle Goods/PSI...) appears
  as buttons in the game's own layout. A tap moves the game's cursor there and
  confirms, so the game itself does everything as usual.
- **Continue where you left off**: if the app is closed mid-game, the title screen
  offers to resume from that exact moment.
- **Save backups**: each time the game saves, a copy is kept (the newest 30, labelled with
  who and where, e.g. "Ness Lv 23, Threed"). If a save goes wrong, open **Save backups** on
  the title screen or in Settings, Save file, and tap one twice to go back to it. Going back
  is undoable: the save you left is kept as "Before going back", with the exact moment you
  were at.

## RetroAchievements

Optional. Sign in under Settings > Achievements with your
[retroachievements.org](https://retroachievements.org) account to earn the EarthBound set
in **softcore** mode (save states, cheats and this app's game changes rule out hardcore).
Unlocks pop up at the top right of the top screen, and the Achievements page lists every
achievement with its badge, newest unlocks first.

- Your password is sent to the site once, to sign in, and never stored. Only the login
  token the site returns is kept, in the app's own storage; Sign out deletes it.
- This is the only thing the app uses the internet for. Without signing in it makes no
  network requests.
- Achievements need the original EarthBound (USA) ROM; the site identifies the game by
  the ROM's hash.

## Controls

Modern controls (default; switch off in Settings for the original layout):

| Button | Game |
|---|---|
| D-pad / left stick | Move, move cursors |
| A | Talk, check, read signs on the field; confirm in menus |
| B | Cancel, back; hold on the field to run; ring the bell on the bicycle |
| Start | Open / close the menu |
| Y | Get on / off the bicycle (Ness alone, as in the game) |
| X | Map tab on the bottom screen |
| L1 | Auto-run on / off |
| R1 (hold) | Fast-forward |
| Select | Party HP and money |

Running uses the game's own faster walk (the Skip Sandwich's), so collisions and
everything else behave as in the original.

| Button | Companion |
|---|---|
| L2 / R2 | Previous / next tab |
| Right stick | Scroll |
| L3 / R3 | Previous / next member, chapter, page; map zoom |
| Back | Press twice to quit |
## Safe on your device

Earthbound DS is an ordinary Android app. It runs in its own sandbox like any app from a
store and does not need root, an unlocked bootloader or any system changes.

- **Permissions:** vibration (haptics) and internet (only for the optional
  RetroAchievements sign-in). No storage, location, camera, microphone or contacts access;
  files you import are picked through Android's own file picker.
- **No system tweaks:** it never changes CPU or GPU clocks, fan curves, the Thor's
  performance mode or any system setting. The emulator uses about two-thirds of one CPU
  core in play, and nothing at all in the background.
- **Screen care:** both OLED pictures shift by up to two pixels, a step every 3 minutes;
  they dim after 5 minutes without input on a still picture and let the device sleep after
  15 (10 and 30 minutes regardless of motion), so a paused game does not burn in.
- **Your saves:** the game's battery save is written the way the cartridge writes it, and
  every save is also kept as a backup (the newest 30) that you can go back to.

The app has been tested at length on the AYN Thor. Like all free software, it is provided
"as is", without warranty (see the [licence](LICENSE)). It cannot damage working hardware
on its own; problems such as overheating, battery wear or screen burn-in come from the
device, its settings or how it is used, not from an app running within Android's limits.

## Building

Android (the AYN Thor runs it on its top display and drives the lower display with
the companion):

    cd android
    echo "sdk.dir=/path/to/android-sdk" > local.properties
    gradle assembleDebug

Needs NDK 26.3.11579264 and CMake 3.22.1 from the Android SDK. On first start the
app asks for your ROM.

Desktop (SDL2 window for the game and companion; the headless test tool needs
nothing extra):

    cmake -S . -B build -G Ninja && ninja -C build
    ./build/ebthor path/to/rom.sfc

## Layout

- `third_party/lakesnes`: the SNES core, with additions for wide rendering,
  sub-pixel scrolling and a faster line renderer
- `src/engine`: engine, runtime patches, companion UI, guide, tracker, world map
- `android/`: the app; `tools/`: headless runner and tracer used for testing

## Credits and licences

Made with Claude, prompted by dylosama. The Earthbound DS code is released under the
[MIT licence](LICENSE); it covers this project's code only, not the game. Third-party code and its licences are listed
in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). EarthBound is a trademark of its
owners; this project is not affiliated with or endorsed by them.
