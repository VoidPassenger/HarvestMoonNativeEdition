# Harvest Moon: Native Edition

**Native Edition is an independent fork of [HarvestMoonSnesDecomp](https://github.com/RodoLy/HarvestMoonSnesDecomp)**, the native C reimplementation of Harvest Moon for SNES.

> [!IMPORTANT]
> **Please report bugs found in Native Edition to the maintainer of this fork. Do not open reports for this fork on the original project's issue tracker.** Include your platform, the scene where the problem occurred and the steps to reproduce it.

**English** · [Español](README.es.md) · [Português do Brasil](README.pt-BR.md)

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/harvestmoonnativeedition)

[Quick start](HOW_TO_PLAY.txt) · [Technical guide](GUIDE.md)

## What's new in Native Edition

| Main menu | Pause menu with a farm preview |
|---|---|
| ![Main menu](docs/screenshots/launcher.png) | ![Pause menu with a farm preview](docs/screenshots/menus/pause.png) |

### Widescreen and camera

| Original (4:3) | Widescreen (16:9) |
|---|---|
| ![4:3](docs/screenshots/widescreen_off.png) | ![16:9](docs/screenshots/widescreen.png) |

- Choose **4:3**, **16:9** or **Without limit** to follow the display's aspect ratio. The introductory road, three-way crossroads and mountain lookout have scenery extending into the wider view. At the crossroads, the player enters and exits at the visible edges, and the hitchhiking truck moves through the extended area at a consistent speed.
- The lookout extends the mountain slopes, sky and forest. Roadside fixes address clipped bushes, repeated objects, fence seams and grass that kept its dry color in the rain. Fades on supported maps cover the wider scene.
- Player-centered zoom offers **100%, 125%, 150% and 200%**. Dialogue boxes stay horizontally centered near map edges and keep their reading size with zoom enabled. Camera fixes also cover cutscene and menu transitions.

### Choose how to play

Start a diary in **Original Mode**, **Enhanced Mode** or **Custom**. Enhanced Mode gives you 25% more endurance and six minutes of real time from 6 a.m. to 6 p.m. Open **Improvements** while playing to adjust the current diary. You can choose extra land to the east and south, change day length or enable unlimited endurance.

| Enhanced Mode | Original Mode |
|---|---|
| ![Enhanced Mode](docs/screenshots/menus/enhanced-mode.png) | ![Original Mode](docs/screenshots/menus/original-mode.png) |

| Controls and picture | Borders, sound and language |
|---|---|
| ![Controls and picture](docs/screenshots/options.png) | ![Borders, sound and language](docs/screenshots/menus/display-and-sound.png) |

| Farm and HUD settings | Endurance and day length |
|---|---|
| ![Farm and HUD settings](docs/screenshots/menus/improvements.png) | ![Endurance and day length](docs/screenshots/menus/endurance-and-time.png) |

| Cheats | Mods |
|---|---|
| ![Cheats](docs/screenshots/menus/cheats.png) | ![Mods](docs/screenshots/menus/mods.png) |

[Title screen settings](docs/screenshots/title_options.png)

### A bigger barn and chicken coop

Enable **Expand livestock buildings** and finish the last house upgrade. The carpenter will expand both buildings for **5,000 G and 400 lumber**. Work starts the next day and takes three days. The new barn holds **20 cows** and the coop holds **20 hens**.

| Expanded barn and different cow coats | White Leghorn and ISA Brown hens |
|---|---|
| ![Expanded barn and different cow coats](docs/screenshots/livestock/expanded-barn.png) | ![White Leghorn and ISA Brown hens](docs/screenshots/livestock/expanded-coop.png) |

With **Animal variety**, cows have different coat patterns. Choose White Leghorn or ISA Brown at the shop. ISA Brown hens lay brown eggs that sell for more. You can also buy up to 99 doses of cow medicine at once.

| The carpenter finishes the expansion | Expanded barn and coop |
|---|---|
| ![The carpenter finishes the expansion](docs/screenshots/livestock/expansion-complete.png) | ![Expanded barn and coop](docs/screenshots/livestock/barn-and-coop.png) |

### Farm helper Milo

- **New diary with Farm helper enabled.** The empty guest house is already at the north end of the farm, behind your farmhouse. Milo visits on **Spring 10, Year 1**.
- **Enabled during play.** The house appears **the next morning**. Step outside your farmhouse to meet Milo, even if Spring 10 has passed. A construction crew or a story event may delay the conversation.

Offer him the guest house and set up to **three tasks a day**. He can harvest and water crops, clear weeds and rocks, collect eggs before feeding the hens, and feed, brush and milk the cows. He delivers produce to the shipping box and tells you about sick cows.

| Milo’s weekly schedule | Pick a task |
|---|---|
| ![Milo’s weekly schedule](docs/screenshots/milo/weekly-schedule.png) | ![Pick a task](docs/screenshots/milo/task-picker.png) |

Use the book on his table to plan the week. Changes to today’s row take effect next week. To change today’s work immediately, speak to Milo and confirm the new plan.

| Hiring Milo | A place to stay |
|---|---|
| ![Hiring Milo](docs/screenshots/milo/job-offer.png) | ![A place to stay](docs/screenshots/milo/lodging-request.png) |

| Moving in | Inside the guest house |
|---|---|
| ![Moving in](docs/screenshots/milo/moving-in.png) | ![Inside the guest house](docs/screenshots/milo/guest-house.png) |

| Brushing a cow | Milking |
|---|---|
| ![Brushing a cow](docs/screenshots/milo/brushing-a-cow.png) | ![Milking](docs/screenshots/milo/milking.png) |

| Collecting eggs | Breaking rocks |
|---|---|
| ![Collecting eggs](docs/screenshots/milo/collecting-eggs.png) | ![Breaking rocks](docs/screenshots/milo/breaking-rocks.png) |

### Paint, tool storage and the hay bag

Choose from **36 colors** at the tool shop. Paint the farmhouse, barn, coop and tool shed independently. The larger shed has a separate shelf for **five colors**. Take a can directly from its spot. When the shelf is full, choose which color to replace before confirming a purchase.

| Paint colors at the shop | Inside the larger tool shed |
|---|---|
| ![Paint colors at the shop](docs/screenshots/paint/shop-palette.png) | ![Inside the larger tool shed](docs/screenshots/paint/expanded-tool-shed.png) |

| Confirm a color | Five cans on the paint shelf |
|---|---|
| ![Confirm a color](docs/screenshots/paint/confirm-purchase.png) | ![Five cans on the paint shelf](docs/screenshots/paint/five-paint-cans.png) |

| Blue farmhouse and green barn | Tool shed exterior |
|---|---|
| ![Blue farmhouse and green barn](docs/screenshots/paint/painted-farm.png) | ![Tool shed exterior](docs/screenshots/paint/tool-shed-exterior.png) |

With the larger shed enabled, Ann’s father visits **five days after you hire Milo**, or on the next free morning. Three days after his visit, buy the **hay bag** for **200 G**. Pick it up from the middle shelf on the left. Fill it at the feed chute, then serve one portion per empty trough. It holds **12 portions**. The tool guide is in the upper right of the shed.

Equip the bag and use the tool button at the chute. If you face the sign below it, the action button reads the sign and the tool button fills the bag. With infinite stock enabled, the silo stays at 999. Check the bag’s count in Inventory.

### Stone storage and reinforced fences

After the first house upgrade, ask the carpenter to improve the lumber stack for **500 G**. Break rocks with the hammer to store stone. Each reinforced fence section uses **one stone and two lumber** and is 80% less likely to break in bad weather. You can also restore the stone walls behind the fully upgraded house and barn.

| Work in progress | Reinforced fences |
|---|---|
| ![Work in progress](docs/screenshots/construction/carpenter-at-work.png) | ![Reinforced fences](docs/screenshots/construction/reinforced-fences.png) |

| Choose the fence project | The carpenter’s offer | Stone storage ready |
|---|---|---|
| ![Choose the fence project](docs/screenshots/construction/fence-project.png) | ![The carpenter’s offer](docs/screenshots/construction/stone-storage-offer.png) | ![Stone storage ready](docs/screenshots/construction/stone-storage-ready.png) |

**Cheats** include infinite stored stone, a visit from Milo, full livestock buildings and a cure for sick cows. Some actions appear only when their requirements are met.

### Touch controls and menus

- **Contextual buttons** show actions as they become available, including talking, picking up or giving an item, using tools, fishing, reading a diary, and entering or leaving the hot spring. At a shop, **$** starts the purchase and **✓** advances or confirms the dialogue. Tapping while dialogue is being written reveals the page.
- **Android 8 and later.** One APK supports phones, tablets and Android TV, including 32-bit ARMv7 (`armeabi-v7a`), ARM64 and x86_64.
- **Android TV** shows action icons and names when using the remote. Press **OK** to perform a single action or open the list. Use the D-pad to choose, **OK** to confirm and **Back** to cancel. Hold **OK** for half a second for inventory, tool switching and the walk/run toggle. Connecting a gamepad hides the prompts until you disconnect it.
- Use the analog stick or circular D-pad, or switch to classic SNES buttons. A touch near the stick brings it within reach. An action stays held when the finger slides off its button and releases when the finger lifts. On Android, optional **Tap to walk** moves the player toward a tapped spot and shows a directional pad for choices.
- Drag controls to reposition them, drag or pinch to resize them, change individual or global opacity, hide controls or restore the default layout. Contextual mode also lets you position the player portrait, clock, equipment and animal shortcuts.
- The title and save-selection screens support touch, including skipping the attract demo, choosing a save and going back. Starting a new game over an occupied slot asks for confirmation. The launcher places the Native Edition logo beside the menu over the animated clouds. In-game settings support clicking, tapping and scrolling. On mobile, controller hints appear when a controller is connected.
- Under **Options → Language**, choose English, Spanish, Italian, Brazilian Portuguese, French, German or Russian for the native menus, inventory and hints. Original story dialogue uses the language of the loaded ROM.

- The opening dialogue stays aligned when the name-entry screen opens. A closed shop door shows a touch prompt when there is a notice to read. During the first day, counters display the actions available there.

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

### Gameplay HUD, animals and inventory

- The analog clock shows the time underneath. The player portrait has a stamina ring that changes from green to orange and then red as energy falls. Tap the clock on touch screens to use Select.
- Hand and backpack items appear side by side, with the equipped slot highlighted. The pair disappears when both slots are empty. On Android, tapping a slot swaps equipment.

**Enhanced Mode** enables **Nearby hearts**. You can change it under **Improvements → Quality of life** to see each nearby candidate’s portrait, name and heart count above them. Turning on **Male suitors** adds the five men in town and, once hired, Milo. The game shows up to three of the closest candidates on desktop and one on Android.

| Nina | Ann |
|---|---|
| ![Nina’s portrait, name and hearts above her](docs/screenshots/nearby_hearts.png) | ![Ann’s portrait, name and hearts above her](docs/screenshots/nearby_hearts_ann.png) |

- Dog and horse portraits appear when the animal is owned and on the current map. Tap its portrait on Android to whistle. The dog and horse use side-facing portraits here and in the Animals tab. The dog, foal and adult horse can find a route around obstacles to reach the player when called.
- The **Harvest Moon 64-style menu** (**M**) supports mouse and touch. Click or tap once to inspect an item and again to select it, or hold and drag it between supported slots. You can rearrange tools and move eligible items between the hand, backpack and optional nine-slot crop bag. Disabling the bag removes its grid. With **Remote tool shed** off, stored tools remain visible and the menu directs you to the shed to collect them. The Animals tab includes the dog and horse.
- Save states include a screenshot preview focused on the player, making it easier to recognize a location before loading.

### Cheats and defaults

Each diary keeps its improvements, ongoing cheats and tool order. Older diaries start with the existing device settings. New quick states include these options and leave the diaries untouched until the next in-game save. Language, volume and button mappings stay on the device.

On launch, the app checks this fork's stable GitHub releases. **Update now** opens the download page. **Not now** postpones the same reminder until the third subsequent launch. The animated download icon remains available in the launcher.

- **Stop the clock** freezes daytime progression while sleeping still advances the day. The cheat menu also offers unlimited water, full feed troughs, maximum hearts and happiness, 999 shipments of each crop, walking through walls, and controls for money, stamina, supplies and weather.
- With a diary loaded, you can upgrade the house overnight, fill the tool shed, grant ten power berries, equip a chosen tool in the hand or backpack, set the time or change the next wake-up date.
- **Cheats → Tool level** sets your tools and Milo’s to level 1 (basic) or 2 (gold). Level 2 replaces the four basic tools with their gold versions and the watering can with the sprinkler. Turning the cheat off keeps the current tools. The horse cheats unlock the crossroads encounter early and give an owned horse its adult form and saddlebags. All three options start disabled.
- **Farm cleanup.** Clear weeds, rocks, boulders, and stumps from the farm in one action under Improvements → Cheats. Fences, broken fences, and crops are preserved.
- **Mountain path.** An optional cheat opens the path blocked by the boulder before the earthquake without changing the date or marking the story event as completed.

- Fresh desktop installations start in **fullscreen 16:9**. Android starts in **Without limit** with contextual buttons and an analog stick. Smooth picture mode, gameplay icons and the Harvest Moon 64-style menu start enabled. The crop bag is included in Enhanced Mode. Remote tool shed and Android tap-to-walk start disabled. Existing installations keep their saved preferences.

### A launcher in the look of the game

The globe button on the Native Edition menu and the title screen opens ROM and interface language settings. The ROM picker checks for `.smc` files with any name next to the executable or, on Android and Android TV, in `/sdcard/` and `/sdcard/Download/`. Each version appears once with its region flag. Choose **Yes** to use it or browse manually if Android limits access to these folders.

| Select a ROM | Confirm the detected region |
|---|---|
| ![Select a ROM](docs/screenshots/menus/rom-select.png) | ![Confirm the detected region](docs/screenshots/menus/rom-library.png) |

PlayStation and Xbox controllers take priority over generic devices. By default, **✕** or **A** confirms and **○** or **B** goes back. If you previously remapped your controller, choose **Controls → Gamepad → Default buttons** to use automatic mapping again.

The program's first screen, drawn at the SNES's resolution with the game's
wooden frames; in the game it opens with **Esc** (or L3 / Guide), with the
game paused.

- **Options**: full screen, window size, sharp or exact pixels, vsync,
  widescreen, sprites without flicker, volume, fast-forward speed, language.
- **Controls**: **gamepads are mapped automatically** (Xbox, PlayStation,
  Switch Pro, 8BitDo… USB or Bluetooth): plug one in and play. Every
  button and key can still be changed.
- **Save states**: 10 slots (F1–F10 load, Shift+F1–F10 save).

| Keyboard shortcuts | DualSense button mapping |
|---|---|
| ![Keyboard shortcuts](docs/screenshots/controls.png) | ![DualSense button mapping](docs/screenshots/gamepad.png) |

### Harvest Moon 64-style pause menu *(M or R3)*

Open the journal with **M**, **R3** or the stamina portrait on touchscreens. Switch tabs with **C / V**, the shoulder buttons or a tap. The new sky and meadow fill wide screens. The cards keep the date, equipped tools, money and stamina visible.

Inspect a tool, then select it again to equip it. Drag items between compatible slots or choose **Move items**. The remote shed option lets you take tools away from the shed. In **Hearts**, use Up and Down or the arrow to switch groups when male suitors are enabled.

| Inventory and crop bag | Hearts |
|---|---|
| ![Inventory and crop bag](docs/screenshots/pause_tools.png) | ![Hearts](docs/screenshots/pause_hearts.png) |

The bottom row is the **crop bag**. Each of its nine slots holds up to ten matching items. Press **Q** to store or retrieve an item. Hold **Q** at the shipping box to ship the selected stack.

**Farm** shows today’s shipments, supplies and tomorrow’s forecast. Select a cow or chicken in **Animals** to check its age, feeding and care. Scroll to see the rest of the herd.

| Farm | Animals |
|---|---|
| ![Farm](docs/screenshots/pause_farm.png) | ![Animals](docs/screenshots/pause_animals.png) |

### Male suitors

With **Farm helper** and **Male suitors** enabled, hiring **Milo** adds him to the Hearts tab. Choose **Talk** when he is at home or chat with him on the job. He loves corn, large milk and cake. Talk to him at home at five hearts for his sunset invitation. At ten hearts, upgrade your house at least once and show him the Blue Feather. He keeps his work schedule and guest house after the wedding.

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

### The Goddess of Spring

Offerings at her pond on the mountain raise her hearts (an improvement, off
by default). At ten hearts, a **Golden Feather** shown at her pond calls her
out of the water; a week later **the wedding** plays in front of the church,
with the seven Harvest Sprites as guests. Married, she floats through the
wife's day, blesses the field at midday, talks to you, can have
**children** and walks with you in **the ending**. Her face and hearts are
in the pause menu ([details](CHANGELOG.md)).

| The Goddess’s hearts | The wedding | At home |
|---|---|---|
| [<img src="docs/screenshots/goddess_hearts.png" alt="Hearts" width="512">](docs/screenshots/goddess_hearts.png) | ![Wedding](docs/screenshots/goddess_wedding.png) | ![Home](docs/screenshots/goddess_home.png) |

| Talking | A child | The ending |
|---|---|---|
| ![Talking](docs/screenshots/goddess_talk.png) | ![Child](docs/screenshots/goddess_child.png) | ![Ending](docs/screenshots/goddess_ending.png) |

### More improvements

- The **crop bag** also holds fodder from the silo. Press **X** in the pause menu to ship one item from the selected stack.
- **Hand feeding**: in the barn, A with fodder in your hands facing a grown
  cow, and she eats it from your hand (fed for the day, her trough empty). The Animals tab shows which cows and hens have eaten.
- **Your wife helps**: married, with her ten hearts, she offers to help
  for a day, three or a week; mornings she feeds the animals and waters
  (half of the work at most, each plant as long as you would).
- **Her old clothes some days**: one day in two she wears the clothes from
  before the wedding.
- **Walk through crops** (they sway as you pass) and **one seed at a time**.
- **Mouse controls** let you click nearby to use a tool, click farther away to walk, or right-click to approach and interact. Click and tap movement find a path around obstacles.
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

## Play it

> [!IMPORTANT]
> **You need your own, legally obtained copy of Harvest Moon (USA, Europe or Germany) or Bokujou Monogatari (Japan).** No
> ROM and nothing taken from it is included: the first time, the program
> asks for your copy, checks it and remembers it. Please don't ask for ROMs.

Download a Native Edition build from this fork's releases, or [build from source](#building-and-checking).

**[Download the latest release](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/latest)** · [All releases](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases)

| Platform | Download | Or build it yourself |
|---|---|---|
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon/icons/windows8/windows8-original.svg" width="18" height="18" alt=""> **Windows** 10/11 | [Windows ZIP](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/latest): unzip, open `HarvestMoonNative.exe` | `build.bat` |
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon/icons/apple/apple-original.svg" width="18" height="18" alt=""> **macOS** 11+ | [macOS ZIP](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/latest): unzip, double-click `Harvest Moon.command` | `build_mac.command` |
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon/icons/android/android-original.svg" width="18" height="18" alt=""> **Android / Android TV** 8+ | [Android APK](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/latest): open it on the device to install it | `build_android.bat` (on Windows) |
| <img src="https://cdn.jsdelivr.net/gh/devicons/devicon/icons/linux/linux-original.svg" width="18" height="18" alt=""> **Linux** (x86_64) | [Linux tar.gz](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/latest): unpack, run `./HarvestMoonNative` | [see below](#building-and-checking) |

The in-game ROM picker also accepts a ZIP containing a .sfc or .smc file and starts the game after extraction. During play, open **Options → Back up diaries** to export both cartridge diaries as one .srm file. **Restore diaries** imports that file and restarts the game. Numbered save states are stored separately.

**Android upgrades.** If the installer reports a signature conflict, export both diaries first. Keep the `.srm` outside the app folder and verify the copy before uninstalling. Install the APK and choose **Restore diaries**. Numbered save states are separate.

**Or from [RecompLauncher](https://recomplauncher.com)** (Windows, Mac,
Linux): it installs the game, asks for your ROM once, checks it and starts
the game straight away, with fullscreen, widescreen and window size on the
game's page. The file that tells it how is
[`recomplauncher.json`](recomplauncher.json), in each desktop package. By hand,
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

## About the upstream reimplementation

<!-- progress -->
![Rewritten in C: 100.00%](https://img.shields.io/badge/rewritten%20in%20C-100.00%25-2f855a)

**100.00%** of the game's code rewritten in C and verified: 45176 of 45176 instructions, 778 of 778 routines (100.0%).
Computed with `python3 tools/progress.py --decomp ../HM-Decomp` over the HM-Decomp disassembly.
<!-- /progress -->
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

### The code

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

### Why the original project exists

The upstream author describes the original project below.

Harvest Moon is one of my favourite games. After the recompilation I
wanted to go further: understand the game routine by routine, and have it
play on that code alone.

**This project was made with the help of AI.** I directed it and
supervised every step: what to do, how it should behave, testing it on my
own PC and deciding what stays. If you don't like that it was made with
AI's help, that's fine: just don't use it.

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
- [Devicon](https://devicon.dev/) supplies the platform icons.

## Legal notice

This repository and its releases **contain no ROM and nothing generated
from one** (no code, graphics, text or music of the game): the programs read
your copy when they start. You need your own legal copy of *Harvest Moon
(USA)*, SHA-256
`73a3aa87ddd5ce5df5ba51292316f42b6e128280179b0a1b11b4dcddc17d4163`, of
*Harvest Moon (Europe)*, SHA-256
`8132c05907286564bff12906df6f30c2dc6166c7e3f2a6dcafadef8aa29106df`, of
*Harvest Moon (Germany)*, SHA-256
`754193f15664d7bdf4f688ed1f3f8e2b280cc8e8c44a365eb1b8d9e218a12699`, or of
*Bokujou Monogatari (Japan)*, SHA-256
`c6f59a195737ff5c5eaa15a9f38e8ec38dcb9f6b62a649a93ac4e0d14ba90392`
(see [docs/versiones/MAP.md](docs/versiones/MAP.md)).

**Harvest Moon** © 1996 Pack-In-Video / AMCCUS, © 1997 Natsume. All
names, characters and graphics belong to their owners; this is a
non-profit fan project, not affiliated with or endorsed by them.

### License

[PolyForm Noncommercial](LICENSE), the same as HarvestMoonSNESRecomp:
free for non-commercial use. It covers this repository's code only, not the
game or its data.
