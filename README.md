# Harvest Moon: Native Edition

**Native Edition is an independent fork of [HarvestMoonSnesDecomp](https://github.com/RodoLy/HarvestMoonSnesDecomp)**, the native C reimplementation of Harvest Moon for SNES.

> [!IMPORTANT]
> **Please report bugs found in Native Edition to the maintainer of this fork. Do not open reports for this fork on the original project's issue tracker.** Include your platform, the scene where the problem occurred and the steps to reproduce it.

**English** · [Español](README.es.md) · [Português do Brasil](README.pt-BR.md)

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/harvestmoonnativeedition)

## 2.3.2

- **Nearby hearts.** This improvement starts off. Enable it under Improvements → Quality of life to show a portrait, name and heart count above nearby candidates. With Male suitors enabled, all five men use the same cards. The display shows up to three of the closest candidates on desktop and one on Android.
- **Pause menu.** The Hearts tab now uses the corrected front-facing portraits for the five male suitors from upstream 1.5.2.
- **Opening dialogue and shop prompts.** The first farm conversation keeps its horizontal alignment as the name screen opens. Contextual touch controls show a prompt at a closed shop door when there is a message to read. During the first day, shop counters offer buttons for available actions, and nearby characters can still be approached directly.
- **RecompLauncher.** Desktop archives place the setup manifest beside the executable at the root. The manifest offers the seven interface languages, system language, and all three widescreen modes. Smooth pixels are the default.

## 2.3.1

Use the globe button in the upper-right corner of the Native Edition menu or the game’s title screen to switch ROMs or change the interface language. On the Native Edition ROM selection screen, choose **Select your ROM**. The supported editions appear for five seconds, then the system file picker opens. Select **OK** to open it immediately.

The crop bag holds nine stacks of ten, including fodder. Select a slot to take or ship its items. Optional hand feeding and daily feeding indicators are available in the barn and Animals tab. USA, Europe and Japan ROMs, community code patches, RecompLauncher save folders and diary backups are supported.

## What's new in Native Edition

### Widescreen and camera

- Choose **4:3**, **16:9** or **Without limit** to follow the display's aspect ratio. The introductory road, three-way crossroads and mountain lookout have scenery extending into the wider view. At the crossroads, the player enters and exits at the visible edges, and the hitchhiking truck moves through the extended area at a consistent speed.
- The lookout extends the mountain slopes, sky and forest. Roadside fixes address clipped bushes, repeated objects, fence seams and grass that kept its dry color in the rain. Fades on supported maps cover the wider scene.
- Player-centered zoom offers **100%, 125%, 150% and 200%**. Dialogue boxes stay horizontally centered near map edges and keep their reading size with zoom enabled. Camera fixes also cover cutscene and menu transitions.

### Touch controls and menus

- **Contextual buttons** show actions as they become available, including talking, picking up or giving an item, using tools, fishing, reading a diary, and entering or leaving the hot spring. At a shop, **$** starts the purchase and **✓** advances or confirms the dialogue. Tapping while dialogue is being written reveals the page.
- Use the analog stick or circular D-pad, or switch to classic SNES buttons. A touch near the stick brings it within reach. An action stays held when the finger slides off its button and releases when the finger lifts. On Android, optional **Tap to walk** moves the player toward a tapped spot and shows a directional pad for choices.
- Drag controls to reposition them, drag or pinch to resize them, change individual or global opacity, hide controls or restore the default layout. Contextual mode also lets you position the player portrait, clock, equipment and animal shortcuts.
- The title and save-selection screens support touch, including skipping the attract demo, choosing a save and going back. Starting a new game over an occupied slot asks for confirmation. The launcher places the Native Edition logo beside the menu over the animated clouds. In-game settings support clicking, tapping and scrolling. On mobile, controller hints appear when a controller is connected.
- Under **Options → Language**, choose English, Spanish, Italian, Brazilian Portuguese, French, German or Russian for the native menus, inventory and hints. Original story dialogue uses the language of the loaded ROM.

### Gameplay HUD, animals and inventory

- The analog clock shows the time underneath. The player portrait has a stamina ring that changes from green to orange and then red as energy falls. On touch screens, tap the portrait to open the enabled inventory menu or the clock to use Select.
- Hand and backpack items appear side by side, with the equipped slot highlighted. The pair disappears when both slots are empty. On Android, tapping a slot swaps equipment.

**Nearby hearts** is off by default. Enable it under **Improvements → Quality of life** to see each nearby candidate’s portrait, name and heart count above them. Turning on **Male suitors** adds the five men to the same display. The game shows up to three of the closest candidates on desktop and one on Android.

| Nina | Shipper |
|---|---|
| ![Nina’s portrait, name and hearts above her](docs/screenshots/nearby_hearts.png) | ![Shipper’s portrait, name and hearts above him](docs/screenshots/nearby_hearts_suitor.png) |

- Dog and horse portraits appear when the animal is owned and on the current map. Tap its portrait on Android to whistle. The dog portrait uses its original yellow sprite colors. Both the dog and the adult horse can find a route around obstacles to reach the player when called.
- The **Harvest Moon 64-style menu** (**M**) supports mouse and touch. Click or tap once to inspect an item and again to select it, or hold and drag it between supported slots. You can rearrange tools and move eligible items between the hand, backpack and optional nine-slot crop bag. Disabling the bag removes its grid. With **Remote tool shed** off, stored tools remain visible and the menu directs you to the shed to collect them. The Animals tab includes the dog and horse.
- Save states include a screenshot preview focused on the player, making it easier to recognize a location before loading.

### Cheats and defaults

- **Stop the clock** freezes daytime progression while sleeping still advances the day. The cheat menu also offers unlimited water, full feed troughs, maximum hearts and happiness, 999 shipments of each crop, walking through walls, and controls for money, stamina, supplies and weather.
- With a diary loaded, you can upgrade the house overnight, fill the tool shed, grant ten power berries, equip a chosen tool in the hand or backpack, set the time or change the next wake-up date.
- Fresh desktop installations start in **fullscreen 16:9**. Android starts in **Without limit** with contextual buttons and an analog stick. Smooth picture mode, gameplay icons and the Harvest Moon 64-style menu start enabled. Remote tool shed, crop bag and Android tap-to-walk start disabled. Existing installations keep their saved preferences.

## About the upstream reimplementation

<!-- progress -->
![Rewritten in C: 100.00%](https://img.shields.io/badge/rewritten%20in%20C-100.00%25-2f855a)

**100.00%** of the game's code rewritten in C and verified: 45176 of 45176 instructions, 778 of 778 routines (100.0%).
Computed with `python3 tools/progress.py --decomp ../HM-Decomp` over the HM-Decomp disassembly.
<!-- /progress -->
![platform: Windows / macOS / Linux / Android](https://img.shields.io/badge/platform-Windows%20x64%20%7C%20Windows%20ARM64%20%7C%20macOS%20%7C%20Linux%20%7C%20Android-blue)
![ROM: not included](https://img.shields.io/badge/ROM-not%20included-red)


The whole game rewritten, routine by routine, as C a person can read and
change, and **playable on that C alone**. Every routine was checked against
the original byte for byte (the whole memory, the CPU registers and the DMA
registers must come out identical). Strictly speaking it is a C
*reimplementation*: the game was written in 65816 assembly, so there was no
original C to recover. It builds on the community disassembly
[HM-Decomp](https://github.com/ElisaS-Codes/HM-Decomp) (ElisaS-Codes and
DasK) and is a sister project of
[HarvestMoonSNESRecomp](https://github.com/RodriLoy/HarvestMoonSNESRecomp).

## Play it

> [!IMPORTANT]
> **You need your own, legally obtained copy of Harvest Moon (USA or Europe) or Bokujou Monogatari (Japan).** No
> ROM and nothing taken from it is included: the first time, the program
> asks for your copy, checks it and remembers it. Please don't ask for ROMs.

Download a Native Edition build from this fork's releases, or [build from source](#building-and-checking).

**[⬇ Download v2.3.2](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/tag/v2.3.2)** · [All releases](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases) · [Changelog](CHANGELOG.md)

| | Download | Or build it yourself |
|---|---|---|
| **Windows** 10/11 | [**HarvestMoon-2.3.2-Windows.zip**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Windows.zip): unzip, open `HarvestMoonNative.exe` | `build.bat` |
| **Mac** (macOS 11+) | [**HarvestMoon-2.3.2-Mac.zip**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Mac.zip): unzip, double-click `Harvest Moon.command` | `build_mac.command` |
| **Android** 8+ | [**HarvestMoon-2.3.2-Android.apk**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Android.apk): open it on the device to install it | `build_android.bat` (on Windows) |
| **Linux** (x86_64) | [**HarvestMoon-2.3.2-Linux.tar.gz**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Linux.tar.gz): unpack, run `./HarvestMoonNative` | [see below](#building-and-checking) |

The in-game ROM picker also accepts a ZIP containing a .sfc or .smc file and starts the game after extraction. During play, open **Options → Back up diaries** to export both cartridge diaries as one .srm file. **Restore diaries** imports that file and restarts the game. Numbered save states are stored separately.

Android installs the new package, `io.github.voidpassenger.hmnative`, as a separate app. To migrate, copy your .srm before uninstalling the previous app, then use **Restore diaries** in the new one.

**Or from [RecompLauncher](https://recomplauncher.com)** (Windows, Mac,
Linux): it installs the game, asks for your ROM once, checks it and starts
the game straight away, with fullscreen, widescreen and window size on the
game's page. The file that tells it how is
[`recomplauncher.json`](recomplauncher.json), in every download (it points to this fork's releases). By hand,
the same start is `HarvestMoonNative --no-launcher --game "path/to/rom.sfc"`.
With only a controller: **L3** (or Guide) opens the game's own menu, the
line at its bottom names your pad's buttons for choosing and going back.

> [!NOTE]
> **The first time, your computer or phone will warn you: that is
> expected.** The programs are not signed with a paid certificate and the
> APK is not from the Play Store. Windows: **More info → Run anyway**. Mac:
> right-click → **Open**. Android: allow installing apps from your browser
> or file manager. The downloads are built by GitHub from this public
> source (the **Actions** tab) and each release lists their SHA-256.

**On Android** the controls are drawn on the screen in the look of the
game's menus (they hide when you use a gamepad or the device's buttons).
On a two-screen device like the **AYN Thor**, the pause menu stays live on
the lower screen, used by touch (launch the app on the top screen).

| Classic buttons in widescreen | Classic buttons in 4:3 |
|---|---|
| ![Classic buttons in widescreen](docs/screenshots/android_classic_wide.jpg) | ![Classic buttons in 4:3](docs/screenshots/android_classic_4_3.jpg) |

In contextual mode, buttons appear for the actions available to the player, such as using a tool or picking up an animal.

| Widescreen | 4:3 with a tool | 4:3 with an interaction available |
|---|---|---|
| <img src="docs/screenshots/android_context_wide.jpg" alt="Widescreen" width="260"> | <img src="docs/screenshots/android_context_tools.jpg" alt="4:3 with a tool" width="260"> | <img src="docs/screenshots/android_context_dog.jpg" alt="4:3 with an interaction available" width="260"> |

## What it brings

Native Edition also includes the following features from the original project.

### A launcher in the look of the game

The program's first screen, drawn at the SNES's resolution with the game's
wooden frames; in the game it opens with **Esc** (or L3 / Guide), with the
game paused.

- **Options**: full screen, window size, sharp or exact pixels, vsync,
  widescreen, sprites without flicker, volume, fast-forward speed, language.
- **Controls**: **gamepads are mapped automatically** (Xbox, PlayStation,
  Switch Pro, 8BitDo… USB or Bluetooth): plug one in and play. Every
  button and key can still be changed.
- **Save states**: 10 slots (F1–F10 load, Shift+F1–F10 save).

| Launcher | Title screen settings button | Options |
|---|---|---|
| ![Launcher](docs/screenshots/launcher.png) | ![Title screen settings button](docs/screenshots/title_options.png) | ![Options](docs/screenshots/options.png) |

| Keyboard | Gamepad |
|---|---|
| ![Keyboard](docs/screenshots/controls.png) | ![Gamepad](docs/screenshots/gamepad.png) |

### Widescreen

The original project added widescreen map and title rendering. Native Edition's
additional scene coverage and aspect ratio settings are described above.

| Original (4:3) | Widescreen |
|---|---|
| ![4:3](docs/screenshots/widescreen_off.png) | ![16:9](docs/screenshots/widescreen.png) |

### Harvest Moon 64-style pause menu *(M or R3)*

Date, money and stamina; your tools and the tool shed; each girl's hearts;
the farm's status; and every cow and chicken with its own sprite, hearts
and today's care. The menu uses sprites from your ROM alongside custom HUD artwork.

| Inventory | Hearts | Farm | Animals |
|---|---|---|---|
| ![Inventory](docs/screenshots/pause_tools.png) | ![Hearts](docs/screenshots/pause_hearts.png) | ![Farm](docs/screenshots/pause_farm.png) | ![Animals](docs/screenshots/pause_animals.png) |

### New: male suitors

Five men can be courted as the girls are (an improvement, off by default):
**Eve's fan**, **a carpenter**, **Ann's father** and **the two shipping
workers**. Each has his own favourite gifts, lines in the game's text box,
hearts in the pause menu, a **heart event** at five hearts, a dance at the
Flower and Harvest festivals and his own line on the Star Night. At ten
hearts the Blue Feather brings **the wedding** (the game's own scene);
married, he lives the wife's day in the house and on the farm, and with
"Your wife helps" he does her chores. Children come by **adoption**: two
Harvest Sprites bring the baby to the crib. He is in **the ending** too.
Everything is kept in the diary ([details](CHANGELOG.md),
[the plan](docs/suitors/PLAN.md)).

| The wedding | At home |
|---|---|
| ![The wedding](docs/screenshots/suitors_wedding.png) | ![At home](docs/screenshots/suitors_home.png) |

### New: the Goddess of Spring

Offerings at her pond on the mountain raise her hearts (an improvement, off
by default). At ten hearts, a **Golden Feather** shown at her pond calls her
out of the water; a week later **the wedding** plays in front of the church,
with the seven Harvest Sprites as guests. Married, she floats through the
wife's day, blesses the field at midday, talks to you, can have
**children** and walks with you in **the ending**. Her face and hearts are
in the pause menu ([details](CHANGELOG.md)).

| Her hearts | The wedding | At home | Talking | A child | The ending |
|---|---|---|---|---|---|
| ![Hearts](docs/screenshots/goddess_hearts.png) | ![Wedding](docs/screenshots/goddess_wedding.png) | ![Home](docs/screenshots/goddess_home.png) | ![Talking](docs/screenshots/goddess_talk.png) | ![Child](docs/screenshots/goddess_child.png) | ![Ending](docs/screenshots/goddess_ending.png) |

### More improvements

- **Crop bag** (with the pause menu): Q keeps what you carry, fodder from
  the silo too: 9 places of up to 10 of a kind, and takes out of the place
  you mark in the pause menu; held at the shipping box, it ships that
  place, all of it.
- **Hand feeding**: in the barn, A with fodder in your hands facing a grown
  cow, and she eats it from your hand (fed for the day, her trough empty).
- **Your wife helps**: married, with her ten hearts, she offers to help
  for a day, three or a week; mornings she feeds the animals and waters
  (half of the work at most, each plant as long as you would).
- **Her old clothes some days**: one day in two she wears the clothes from
  before the wedding.
- **Walk through crops** (they sway as you pass) and **one seed at a time**.
- **Mouse controls**: click to use a tool, walk or talk.
- **Endless game**, **fast text**, **longer days**, **fast forward** (Tab) and **cheats**.

### Mods from the community

Open **Improvements → Mods** to enable **The Goddess of Spring** or **Male suitors**. Both built-in mods are off by default.

New pictures, text, maps or music as IPS / BPS patches, in a folder inside
`mods/`; the launcher's **Mods** page turns each one on or off. Your ROM
file is never changed. How to make one: [docs/MODS.md](docs/MODS.md).

### Keys

| Key | SNES / action |
|---|---|
| Arrows · X Z S A · C V | D-pad · A B X Y · L R |
| Enter · Right Shift | Start · Select |
| Esc · M · Tab (held) | Launcher · pause menu · fast forward |
| F1…F10 · Shift+F1…F10 · F11 | Load · save a state · full screen |

## The code

All 778 routines of the game are in `src/`, one file per system (the
weather, the farm, the animals, the events, the menus…), with readable
names: `src/hm_vars.h` names once every variable the files share, with a
note on what it is for, and `src/hm_regs.h` the console's registers.
**[GUIDE.md](GUIDE.md)** explains how the game works inside, for someone
new to it, with everything found along the way (the weather's odds, the
original game's bugs…). Spanish: [GUIDE.es.md](GUIDE.es.md).

- `src/` — the routines, and the checker that compares them with the
  original (`hm_decomp.c`).
- `native/` — the playable build: the window, sound and pads (`main.c`),
  the launcher, the improvements, and the console's picture and sound chips
  (`native/chips/`, from snesrecomp, unmodified).
- `tools/`, `scripts/` — the checks and their playthroughs.
- `DECOMPILATION.md` (the method) and `STATUS.md` (notes), in Spanish.

### Building and checking

```
cmake -S native -B build/native && cmake --build build/native
build/native/HarvestMoonNative /path/to/your/rom.sfc
```

For Windows from Linux add `-DCMAKE_TOOLCHAIN_FILE=native/mingw-w64.cmake`.
To check the routines against the original, with
[HarvestMoonSNESRecomp](https://github.com/RodriLoy/HarvestMoonSNESRecomp)
and HM-Decomp next to this folder:

```
tools/build.sh --rom /path/to/your/rom.sfc
HM_ROM=/path/to/your/rom.sfc tools/check.sh 2000 10
```

## Why the original project exists

The upstream author describes the original project below.

Harvest Moon is one of my favourite games. After the recompilation I
wanted to go further: understand the game routine by routine, and have it
play on that code alone.

**This project was made with the help of AI.** I directed it and
supervised every step: what to do, how it should behave, testing it on my
own PC and deciding what stays. If you don't like that it was made with
AI's help, that's fine: just don't use it.

## Legal notice

This repository and its releases **contain no ROM and nothing generated
from one** (no code, graphics, text or music of the game): the programs read
your copy when they start. You need your own legal copy of *Harvest Moon
(USA)*, SHA-256
`73a3aa87ddd5ce5df5ba51292316f42b6e128280179b0a1b11b4dcddc17d4163`, of
*Harvest Moon (Europe)*, SHA-256
`8132c05907286564bff12906df6f30c2dc6166c7e3f2a6dcafadef8aa29106df`, or of
*Bokujou Monogatari (Japan)*, SHA-256
`c6f59a195737ff5c5eaa15a9f38e8ec38dcb9f6b62a649a93ac4e0d14ba90392`
(see [docs/versiones/MAP.md](docs/versiones/MAP.md)).

## License

[PolyForm Noncommercial 1.0.0](LICENSE), the same as HarvestMoonSNESRecomp:
free for non-commercial use. It covers this repository's code only, not the
game or its data.

## Credits

- [HM-Decomp](https://github.com/ElisaS-Codes/HM-Decomp) by ElisaS-Codes and
  DasK: the disassembly, the names and the RAM map.
- [snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp)
  (RetroPortingToolKit / Matthew Stanley): the recompiler the checker runs
  on, and the picture and sound chips (`native/chips/`, with their licenses).
- [HarvestMoonSNESRecomp](https://github.com/RodriLoy/HarvestMoonSNESRecomp):
  the improvements, the pause menu and the RAM map `hm_ram.h`.
- [SDL3](https://libsdl.org): window, sound and gamepads.
- [Recomp Achievements](https://github.com/elripalda/RecompAchievements)
  (RecompLauncher, with rcheevos and cJSON, MIT): the achievements
  (`third_party/rl_achievements/`, with its license).
- [Pixelify Sans](https://github.com/eifetx/Pixelify-Sans) and
  [Tiny5](https://github.com/Gissio/font_tiny5) (SIL OFL): the menus' type.
  The icons and the launcher's farm are drawn for this project.
- **Harvest Moon** © 1996 Pack-In-Video / AMCCUS, © 1997 Natsume. All
  names, characters and graphics belong to their owners; this is a
  non-profit fan project, not affiliated with or endorsed by them.
