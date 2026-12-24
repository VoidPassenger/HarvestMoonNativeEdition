/*
 * hm_vars.h — the game's variables that more than one file uses.
 *
 * Each place in RAM that two or more routine files read or write has one
 * name here, so it is called the same everywhere. The names that the
 * recompilation project already gives (the clock, the money, the bags,
 * HM_GAME_STATE ...) are in hm_ram.h and are not repeated. A place only one
 * file uses is named at the top of that file.
 *
 * The values are ram[] offsets, as in hm_ram.h: $7E:xxxx is 0x0xxxx and
 * $7F:xxxx is 0x1xxxx. The routines that read through the data bank or the
 * direct page use them as they are; the bus helpers (hm_bus_rd8 ...) take
 * WRAM_LONG(name), the same place as a 24-bit address.
 *
 * Sizes: 8b one byte, 16b a word, 24b a long pointer or number.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "hm_ram.h"
#include "hm_shed.h"

#define WRAM_LONG(a)  (0x7E0000 + (a))   /* a ram[] offset as a bus address */

/* ── Direct page ($00-$FF) ─────────────────────────────────────────────────────────────
 * The hm_dp_* helpers take these offsets. Most of the direct page is scratch
 * that each routine uses its own way (those bytes are named in the files);
 * these few keep one meaning everywhere. */
#define HM_TILE_PROPS            0x0D    /* 24b: a long pointer to the map's tile
                                            properties table (the bank in $0F) */
#define HM_TILE_PROPS_BANK       0x0F    /* 8b: its bank */
#define HM_ANIMAL_PTR            0x72    /* 24b $72-$74: an animal's record, as
                                            GetCowPointer / GetChickenPointer leave it */
#define HM_ANIMAL_PTR_BANK       0x74    /* 8b: its bank ($7E) */
#define HM_MENU_FRAMES           0x90    /* 16b: the title menu's frames, to the demo */
#define HM_FADE_FROM             0x92    /* 8b: the fade routines' arguments: the
                                            starting brightness, */
#define HM_FADE_FRAMES           0x93    /* 8b: frames per brightness level, */
#define HM_FADE_TO               0x94    /* 8b: and the brightness the fade ends at */
#define HM_INTRO_STAGE           0x95    /* 8b: the start screens' stage: the intro's
                                            step, then the menu shown (MenuInputs; 5 =
                                            the title screen) */
#define HM_MENU_REDRAW           0x97    /* 8b: 1 = draw the menu again (the choice
                                            changed) */
#define HM_OBJ_X                 0x9B    /* 16b: the game object routines' arguments
                                            (objects.c): the position, */
#define HM_OBJ_Y                 0x9D    /* 16b */
#define HM_OBJ_FLIP              0x9F    /* 16b: the flip (bit 6 across, bit 7 up-down), */
#define HM_OBJ_SPRITE            0xA1    /* 16b: the sprite, */
#define HM_OBJ_PARAM             0xA3    /* 16b: a value for the object's +06, */
#define HM_OBJ_NUMBER            0xA5    /* 16b: and the object's number */
#define HM_OBJ_RESULT            0xA7    /* 16b: their answer: 0 done, $FFFF no room, 1
                                            not in use; ReadGameObject: $FFFF on screen,
                                            $FFFD out of the map */
#define HM_LOAD_BUDGET           0xC7    /* 16b: bytes the sprite piece loader may still
                                            send this frame */
#define HM_SCRIPT_POS            0xC9    /* 24b $C9-$CB: the position in the running
                                            event script */
#define HM_SCRIPT_BANK           0xCB    /* 8b: its bank */
#define HM_EVENT_SLOT            0xCC    /* 24b $CC-$CE: the event slot (CC slot) being
                                            run (events.c) */
#define HM_EVENT_SLOT_BANK       0xCE    /* 8b: its bank */
#define HM_MAP_ANIM              0xCF    /* 24b $CF-$D1: the running map animation's next
                                            step (0 = none; mapedit.c) */
#define HM_MAP_ANIM_BANK         0xD1    /* 8b: its bank */
#define HM_PLAYER_X              0xD6    /* 16b: the player's position in the map, pixels */
#define HM_PLAYER_Y              0xD8    /* 16b */
#define HM_PLAYER_DIRECTION      0xDA    /* 16b: the way the player faces: 0 down, 1 up,
                                            2 right, 3 left */
#define HM_GOBJ_COUNT            0xDC    /* 16b: game objects handed out so far (only
                                            grows, to 40; objects.c) */
#define HM_COLLIDE_X             0xDF    /* 16b: CollideMap's inputs (collision.c): the
                                            position of who moves, */
#define HM_COLLIDE_Y             0xE1    /* 16b */
#define HM_COLLIDE_AHEAD         0xE3    /* 16b: how far ahead the move looks, */
#define HM_COLLIDE_STEP_X        0xE5    /* 16b: and the step (its output: the step
                                            allowed) */
#define HM_COLLIDE_STEP_Y        0xE7    /* 16b */
#define HM_COLLIDE_TILE_1        0xE9    /* 16b: its outputs: the tile types under the
                                            two front corners */
#define HM_COLLIDE_TILE_2        0xEB    /* 16b */
#define HM_CAMERA_X              0xF5    /* 16b: the camera's position in the map */
#define HM_CAMERA_Y              0xF7    /* 16b */

/* ── Sound ($0103-$0119; audio.c) ────────────────────────────────────────────────────── */
#define HM_INSTRUMENT_COUNT      0x0103  /* 8b: how many instruments PrepareSoundEffect
                                            noted */
#define HM_WANTED_SONG           0x0110  /* 8b: the song asked for (audio.c sends the
                                            change) */
#define HM_SOUND_EFFECT          0x0114  /* 8b: the sound effect PlaySoundEffect0A plays, */
#define HM_SOUND_BANK            0x0115  /* 8b: and its bank */
#define HM_PLAYING_SONG          0x0117  /* 8b: the song playing */
#define HM_SONG_LOADED           0x0118  /* 8b: the song whose instruments are loaded (0
                                            for none); the sound effects borrow its
                                            instrument */
#define HM_LOADED_TOOL_SOUND     0x0119  /* 8b: the item whose noises are loaded (0 =
                                            load them again) */

/* ── The pads ($0124-$013B; joypad.c) ──────────────────────────────────────────────────
 * Bit 15 is B, then Y, Select, Start, up, down, left, right, A, X, L, R. */
#define HM_PAD1_HELD             0x0124  /* 16b: pad 1's buttons held */
#define HM_PAD1_LAST             0x0126  /* 16b: last frame's */
#define HM_PAD1_NEW              0x0128  /* 16b: pressed this frame */
#define HM_PAD1_UP               0x012A  /* 16b: let go this frame */
#define HM_PAD1_REPEAT           0x012C  /* 16b: the new presses, plus auto-repeat */
#define HM_PAD2_HELD             0x0130  /* 16b: the same for pad 2 */
#define HM_PAD2_LAST             0x0132  /* 16b */
#define HM_PAD2_NEW              0x0134  /* 16b */
#define HM_PAD2_UP               0x0136  /* 16b */

/* ── Screen ──────────────────────────────────────────────────────────────────────────── */
#define HM_BG2_X                 0x0140  /* 16b: BG2's scroll (the clouds' layer), across */
#define HM_BG2_Y                 0x0142  /* 16b: and down */
#define HM_BG3_Y                 0x0146  /* 16b: BG3's scroll down (the text box's layer) */
#define HM_UNKNOWN_0148          0x0148  /* 8b: cleared by reset.c and FirstNightReset
                                            (day.c); nothing found reads it */
#define HM_LOADED_PALETTE        0x017B  /* 8b: the palette in use (palette.c) */
#define HM_TRANSITION_X          0x017D  /* 16b: where the player appears after a map
                                            transition */
#define HM_TRANSITION_Y          0x017F  /* 16b */
#define HM_MAP_WIDTH             0x0181  /* 8b: the map's width: 1 = one screen (16
                                            tiles), 2 = two (32), else four (64); also an
                                            index of video.c's LAYER_SIZES */
#define HM_GRAPHIC_PRESET        0x0195  /* 8b: the map's graphics preset (x 16 it goes
                                            in the sprites' attributes) */
#define HM_WEATHER_FLAGS         0x0196  /* 16b: weather and day flags: bit 0 the map
                                            scrolls; 1 rain, 2 snow (BG2 clouds, colour
                                            animations); 1 / 3 / 9 special days (the
                                            ranch is closed, no Sunday market); 4 the TV
                                            stays off, some doors shut, song $16; 5 the
                                            clock was already stopped (text.c); 8 today's
                                            special day; 13 a name is to be written (the
                                            names screen); 14 a map transition is to
                                            start; 15 a picture stored as it is
                                            (video.c). Set by SetWeatherFlags (weather.c) */
#define HM_WEATHER_FLAGS_KEPT    0x0198  /* 16b: HM_WEATHER_FLAGS kept during the names
                                            screen */

/* ── Text boxes ($0183-$019B; text.c) ────────────────────────────────────────────────── */
#define HM_TEXT_NUMBER           0x0183  /* 16b: the text being shown (an index of
                                            TEXT_POINTERS) */
#define HM_TEXT_CODE_AT          0x0187  /* 16b: the code the printer is at (its number
                                            in the text) */
#define HM_ARROW_PLACE           0x018A  /* 8b: the choice arrow's place (0-11; the long
                                            lists 0-21) */
#define HM_ARROW_BLINK           0x018B  /* 8b: the arrow's (or the name cursor's) blink:
                                            bit 7 the phase, bits 0-6 a counter */
#define HM_PRINT_LEFT            0x018C  /* 8b: the digits or letters still to print
                                            (PrintDigit: the power of ten) */
#define HM_LAST_OPTION           0x018E  /* 8b: a choice's last option (its options - 1) */
#define HM_ANSWER                0x018F  /* 8b: the option chosen in the last text box (0
                                            = the first, "yes") */
#define HM_TEXT_BOX_LINES        0x0191  /* 8b: the lines of the next text box (0 = pick) */
#define HM_PRINT_NUMBER          0x0192  /* 24b $0192-$0194: the number PrintDigit prints */
#define HM_TEXT_BOX_STATE        0x019B  /* 8b: the text box: bit 0 printing, 1 a letter
                                            this frame, 2 the end, 3 waiting, 4 a choice,
                                            5 waiting at the box's end, 7 a digit was
                                            printed */

/* ── Sprites ─────────────────────────────────────────────────────────────────────────── */
#define HM_GAME_OBJECTS          0x019C  /* GOBJ_MAX records of GOBJ_SIZE bytes: the game
                                            objects (objects.c; their fields below) */
#define HM_OAM_SIZE_USED         0x084A  /* 16b: bytes of the sprite table filled this
                                            frame (objects.c) */
#define HM_PLAYER_GOBJ           0x0905  /* 16b: the player's game object */
#define HM_PLAYER_FLIP           0x090F  /* 16b: the player sprite's flip (a byte x 64) */
#define HM_PLAYER_TIMER          0x0915  /* 16b: the player's object's animation timer,
                                            sign-extended ($FFFF: the animation is over) */
#define HM_OAM_COPY              0xA000  /* the WRAM copy of the sprite table: 128 x 4
                                            bytes, */
#define HM_OAM_COPY_HIGH         0xA200  /* and its high table: 32 bytes */
#define HM_LOAD_COPIES           0xA420  /* the sprite loader's list: 6 bytes each
                                            (source, bank, VRAM) */

/* ── The player ($0878-$0926) ────────────────────────────────────────────────────────── */
#define HM_PLAYER_TILE_1         0x0878  /* 16b: the tile types under the player's front
                                            corners (HM_COLLIDE_TILE_1 / _2 of the last
                                            blocked move) */
#define HM_PLAYER_TILE_2         0x087A  /* 16b */
#define HM_CAMERA_SPEED_X        0x087C  /* 16b: the camera's own movement per frame
                                            (day.c) */
#define HM_CAMERA_SPEED_Y        0x087E  /* 16b */
#define HM_CAMERA_FRAMES         0x0880  /* 8b: for how many frames */
#define HM_FOOTPRINT_X           0x0907  /* 16b: where the player was 8 steps before (the
                                            last footprint) */
#define HM_FOOTPRINT_Y           0x0909  /* 16b */
#define HM_PLAYER_SCREEN_X       0x090B  /* 16b: where the player is on the screen */
#define HM_PLAYER_SCREEN_Y       0x090D  /* 16b */
#define HM_PLAYER_TURN           0x0911  /* 16b: the direction being tried
                                            (playerinput.c) */
#define HM_PLAYER_FACING         0x0913  /* 16b: the facing, copied from HM_PLAYER_TURN
                                            at the frame's end; the direction CollideMap
                                            is given */
#define HM_STEP_COUNT            0x0919  /* 8b: moves since the last footprint (to 8) */
#define HM_STEP_SOUND_TIMER      0x091A  /* 8b: frames to the next step sound (to 16) */
#define HM_TOOL_FRAMES           0x091B  /* 8b: frames of the tool's use (its sound at
                                            $18) */
#define HM_BG2_DRIFT_TIMER       0x091C  /* 8b: frames to the clouds' next drift (to 10;
                                            scroll.c) */
#define HM_SHOWN_ITEM            0x091E  /* 8b: the item the player holds up
                                            (TalkOrTakeShownItem) */
#define HM_PICKED_TILE_BYTE      0x091F  /* 8b: byte +0 of the tile picked up */
#define HM_CARRIED_SLOT          0x0920  /* 8b: the event slot (an animal) being carried */
#define HM_TOOL_SOUND_CHOICE     0x0922  /* 8b: what picks the tool's sound: 0 it lands
                                            on something, 1 it does not, 2 silent
                                            (CheckToolSuccessForSound) */
#define HM_MEAL_CHOICE           0x0924  /* 8b: the meal rolled when the player eats
                                            (0-2, stamina.c / day.c); the eating
                                            animation is $30 + it */
#define HM_IDLE_TIMER            0x0925  /* 8b: frames standing idle (to $F0) */
#define HM_CAN_WATER             0x0926  /* 8b: water left in the watering can */

/* ── The farm ($092E-$0953) ──────────────────────────────────────────────────────────── */
#define HM_GROWN_GRASS_N         0x092E  /* 16b: grass tiles fully grown (one less for
                                            each tuft cut or eaten) */
#define HM_COWS_FED              0x0930  /* 8b: the barn's feed boxes filled today */
#define HM_CHICKENS_FED          0x0931  /* 8b: the coop's feed boxes filled today */
#define HM_COW_TROUGHS           0x0932  /* 16b: one bit per barn feed box with food */
#define HM_CHICKEN_TROUGHS       0x0934  /* 16b: one bit per coop feed box with food */
#define HM_DEAD_COW              0x0937  /* 8b: the cow of the cow's scene (the one that
                                            died) */
#define HM_DOG_TIMER             0x0938  /* 8b: the dog's frames between moods (to $78) */
#define HM_HORSE_TIMER           0x0939  /* 8b: the horse's frames between idle
                                            animations (to $78) */
#define HM_MOLE_TIMER            0x093A  /* 8b: the mole's frames (to $B4; the hoe's mole
                                            clears it) */
#define HM_CHICKEN_TIMERS        0x093B  /* 16b per chicken */
#define HM_COW_TIMERS            0x0953  /* 16b per cow */

/* ── Actions and tools ($096B-$0984) ─────────────────────────────────────────────────── */
#define HM_SOW_STEP              0x096B  /* 8b: which tile of a multi-tile use (the
                                            seeds, the watering can) */
#define HM_TOOL_HITS             0x096D  /* 8b: the hammer's and the axe's hits on a big
                                            stone or a stump */
#define HM_INTERACTION           0x096E  /* 8b: the action PlayerInteractionSelector runs
                                            (with game state bit $40): $43 / $44 sell a
                                            cow / chicken, $56 talk... */
#define HM_INTERACTION_STEP      0x096F  /* 8b: its step */
#define HM_INTERACTION_FRAMES    0x0970  /* 8b: its frame counter */
#define HM_ITEM_FLAGS            0x0974  /* 8b: the map object to spawn or work on
                                            (objects.c): its flags (bit 2: the jump's
                                            sprite), */
#define HM_ITEM_ROUTINE          0x0975  /* 8b: its routine (1 = RunItemRoutine), */
#define HM_ITEM_STATE            0x0976  /* 8b: its state, */
#define HM_ITEM_SPRITE           0x097A  /* 16b: its sprite, */
#define HM_ITEM_FLIP             0x097E  /* 16b: its flip, */
#define HM_ITEM_X                0x0980  /* 16b: its position */
#define HM_ITEM_Y                0x0982  /* 16b */
#define HM_ITEM                  0x0984  /* 8b: the item being worked on (or eaten) */
#define HM_TILE_IN_FRONT_X       0x0985  /* 16b: the tile the player faces
                                            (CalculateTileInFront); where a tool lands,
                                            where StartScriptAtTileInFront starts */
#define HM_TILE_IN_FRONT_Y       0x0987  /* 16b */
#define HM_DOOR_STEP             0x098A  /* 8b: frames of the walk out of a door (to $0D) */
#define HM_TRANSITION_MAP        0x098B  /* 8b: the map a transition goes to (for the
                                            house: its size) */

/* ── Names and menus ($0881-$09A1) ───────────────────────────────────────────────────── */
#define HM_PLAYER_NAME           0x0881  /* 4 bytes: the player's name */
#define HM_NAME_TYPED            0x0885  /* 4 bytes: the name being typed ($B1 = empty) */
#define HM_TEXT_NAME             0x0889  /* 4 words $0889-$088F: a name the text prints
                                            (the cow's) */
#define HM_DOG_NAME              0x0899  /* 4 bytes */
#define HM_HORSE_NAME            0x089D  /* 4 bytes */
#define HM_SEASON_TEXT           0x08B3  /* 6 x 16b: the season's name, as text codes
                                            (LoadDateNames) */
#define HM_JP_SEASON_TEXT        0x08B1  /* 16b: the Japanese version's instead, one
                                            code (its RAM: hm_decomp.h) */
#define HM_JP_WEEKDAY_TEXT       0x08B3  /* 16b: and its weekday's */
#define HM_PLAYER_NAME_WORDS     0x08D5  /* 4 x 16b: 16-bit copies of the names: the
                                            player's, */
#define HM_DOG_NAME_WORDS        0x08DD  /* the dog's, */
#define HM_HORSE_NAME_WORDS      0x08E5  /* the horse's, */
#define HM_KID1_NAME_WORDS       0x08ED  /* and the children's */
#define HM_KID2_NAME_WORDS       0x08F5
#define HM_SCRIPT_BUTTONS        0x08FD  /* 16b: the buttons an event's script waits for,
                                            or presses for the player */
#define HM_WAIT_FRAMES           0x08FF  /* 16b: frames left of an event's wait */
#define HM_TV_FORECAST           0x0990  /* 8b: what the TV shows (its channel;
                                            weather.c) */
#define HM_NAME_CELL             0x0991  /* 16b: the names screen's cell under the cursor
                                            (menus.c) */
#define HM_NAME_PAGE             0x0993  /* 8b: the page shown (0-2; 3 = done) */
#define HM_NAME_COUNT            0x0994  /* 8b: how many letters are typed */
#define HM_NAME_CURSOR_X         0x099B  /* 16b: the cursor's position, across */
#define HM_NAME_CURSOR_Y         0x099D  /* 16b */
#define HM_NAME_FOR              0x099F  /* 8b: whose name the names screen writes: 0 the
                                            player, 1 a cow bought, 2 a calf, 3 the dog,
                                            4 the horse, 5 / 6 the children */
#define HM_SOLD_COW_SLOT         0x09A0  /* 8b: the event slot of the cow being sold */
#define HM_SOLD_CHICKEN_SLOT     0x09A1  /* 8b: the event slot of the chicken being sold */

/* ── Other ($09A3-$B4E6) ─────────────────────────────────────────────────────────────── */
#define HM_VISIT_NIGHTS          0x09A3  /* 8b: nights counted for a visit (to 3; day.c) */
#define HM_FENCE_PIECES          0x09A4  /* 8 bytes $09A4-$09AB: the piece (1-5, 0 none)
                                            at each place; shuffled in town on fall 20
                                            (mapevents.c), taken at the places $1D,
                                            $4A-$50 (actions.c) */
#define HM_EDIT_X                0x09AD  /* 16b: the tile being changed (ChangeMapTile),
                                            pixels */
#define HM_EDIT_Y                0x09AF  /* 16b */
#define HM_TEXT_AUTO_CLOSE_TIMER 0x09B1  /* 16b: frames a mode-6 text box has been open */
#define HM_FESTIVAL_BEST         0x09B5  /* 8b: the festival cow's affection, the best so
                                            far (animals.c) */
#define HM_MAP_TILES             0x09B6  /* 64 x 64 bytes: the current map's tile types */
#define HM_FARM_TILES            0xA4E6  /* 64 x 64 bytes: the farm's own copy of its
                                            tile types (saved) */
#define HM_MAP_OBJECTS           0xB4E6  /* 10 records of 16 bytes: the map objects
                                            (objects.c, items.c) */

/* ── The saved state ($7F:1Fxx) ──────────────────────────────────────────────────────── */
#define HM_MONEY_HIGH            (HM_MONEY + 2) /* 8b: the money's third byte */
#define HM_SHIPPING_MONEY_HIGH   (HM_SHIPPING_MONEY + 2) /* 8b: the shipping money's
                                                            third byte */
#define HM_CHICKEN_N             0x11F0B /* 8b: chickens owned */
#define HM_LUMBER_NEEDED         0x11F0E /* 16b: the lumber the next house extension
                                            needs (250 / 500) */
#define HM_PREGNANCY_DAYS        0x11F12 /* 8b: days until the pregnant cow gives birth */
#define HM_SALE_PRICE            0x11F15 /* 24b: what a sale pays */
#define HM_SALE_PRICE_HIGH       (HM_SALE_PRICE + 2) /* 8b: its third byte */
#define HM_PLANTED_GRASS         0x11F29 /* 16b: grass tiles planted (one more per seed,
                                            one less when one goes); buying an animal
                                            checks it against 16 per animal (actions.c) */
#define HM_NEWBORN_HAPPINESS     0x11F2B /* 8b: the happiness the calf will start with */
#define HM_DOG_X                 0x11F2C /* 16b: the dog's position */
#define HM_DOG_Y                 0x11F2E /* 16b */
#define HM_DOG_MAP               0x11F30 /* 8b: the map the dog is on */
#define HM_HORSE_MAP             0x11F31 /* 8b: the map the horse is on */
#define HM_HORSE_AGE             0x11F32 /* 8b: the horse's days; $15 = grown */
#define HM_BUILD_NIGHTS          0x11F35 /* 8b: nights the house has been building
                                            (day.c) */
#define HM_POWER_BERRIES         0x11F36 /* 8b: power berries eaten */
#define HM_KID1_AGE              0x11F37 /* 16b: the first child's days, from conception */
#define HM_KID2_AGE              0x11F39 /* 16b: the second child's */
#define HM_DAYS_MARRIED          0x11F3B /* 16b: days married (people.c; every 120 the
                                            anniversary) */
#define HM_KID1_NAME             0x11F3D /* 4 bytes: the first child's name */
#define HM_KID2_NAME             0x11F41 /* 4 bytes: the second child's */
#define HM_HEN_EGGS              0x11F45 /* 16b: one bit per hen: she lays an egg */
#define HM_ENDING_STEP           0x11F47 /* 8b: the ending's next part */
#define HM_DEMO_STEP             0x11F48 /* 8b: the next demo of DemoPresentation (0-$0B) */
#define HM_INTRO_STEP            0x11F49 /* 8b: the days of the introduction (0-$1C;
                                            mapevents.c) */
#define HM_SHIPPED_CORN          0x11F4A /* 16b each: the crops shipped */
#define HM_SHIPPED_TOMATOES      0x11F4C /* 16b */
#define HM_SHIPPED_TURNIPS       0x11F4E /* 16b */
#define HM_SHIPPED_POTATOES      0x11F50 /* 16b */
#define HM_RANCH_DEVELOPMENT     0x11F56 /* 16b: the ranch's development (%; farm.c) */
#define HM_DOG_MOOD              0x11F58 /* 16b: one mood bit: 1, 2, 4, 8 or $10 */

/* ── Flag words ($7F:1F5A-$7F:1F7B) ────────────────────────────────────────────────────
 * The bits known so far, with the file that uses them. $5A-$62 and $74-$76
 * are cleared every day; $64-$72 are the story's and are saved. */
#define HM_FLAGS_5A              0x11F5A /* 16b: bit 0 map $37 seen; 1 a cow is being
                                            bought; $02 a cow comes tomorrow; $04 / $08 a
                                            cow / chicken is sold; $10 the bell calls the
                                            cows; $20 an animal bought today; $40 a tool
                                            was used; $80 the medicine; $0100 the miracle
                                            potion; $0200 the fishing rod; $0400 the
                                            shipping scene runs; $0800 its text; $1000 a
                                            cow was left out; $4000 a text box is open;
                                            $8000 the screen is faded in, a scene can be
                                            skipped */
#define HM_FLAGS_5C              0x11F5C /* 16b: $01 time stopped (and stays so); $02 no
                                            weather layer; $04 the event script is over;
                                            $08 no tile checks; $10 shipping at an
                                            object; $20 no control; $40 shipped; the
                                            horse's requests ($10, $20, $40, $0400,
                                            $0800); the mountain's finds of the day
                                            ($2000-$8000) */
#define HM_FLAGS_5E              0x11F5E /* 16b: bit 0 an item shipped this frame; $02 no
                                            animals, the ending, no map extras; $04 no
                                            breakfast; $40 lets a slot face the player;
                                            $80 / $0100 / $0200 sprite palette $71-$73;
                                            $0800 the long walk to bed; $1000 what it
                                            waits for (a map event); $8000 the music goes
                                            on after 18:00, the ending's slide show */
#define HM_FLAGS_60              0x11F60 /* 16b: bit 0 no feeding (set with
                                            HM_WEATHER_FLAGS bit 4); $02 / $04 block the
                                            player's actions (commands 52 / 53), a child
                                            carried; $08 energy frozen, go to map $3C;
                                            $10 calls the dog; $20 sent home; $40
                                            (without $0100) holds a transition; $80 the
                                            demo is over; $0200 the watch shows text
                                            $046A; $0400 the town's scene; $0800 both
                                            diaries were cleared or failed their check;
                                            $1000 / $2000 a chicken / cow at the
                                            festival; $4000 nothing blocks; $8000 no
                                            tools */
#define HM_FLAGS_62              0x11F62 /* 16b day flags */
#define HM_FLAGS_64              0x11F64 /* 16b story flags: bit 0 / 1 the summer /
                                            winter storm seen; $04 a cow was given the
                                            potion; $08 a calf was born; $10 / $20
                                            today's special days; $40 / $80 the house's
                                            first / second extension */
#define HM_FLAGS_66              0x11F66 /* 16b story flags: bits 0-4 the girl married
                                            (Maria ... Eve, a bit each; palette.c: the
                                            child's stage); $20 -> $40; $80 the house is
                                            being built; $0100 it is done; bits 9-12 the
                                            house painted; $2000 the spring's event seen
                                            today; $4000 / $8000 the festival entries */
#define HM_FLAGS_68              0x11F68 /* 16b story flags: $01 a day went by (the ranch
                                            and the shops are open); $80 a dog; $0100 a
                                            horse; $0800 -> $1000; $8000 the golden
                                            hammer */
#define HM_FLAGS_6A              0x11F6A /* 16b story flags: bits 0-3 the gold tools on
                                            sale; $40 a power berry eaten on map $29; $80
                                            the golden hoe; $0400 -> $0800; visits $1000
                                            / $4000 */
#define HM_FLAGS_6C              0x11F6C /* 16b story flags: visits $01, $04, $10 ($01
                                            also: the exits to map $1C closed); $0080 the
                                            anniversary; $0100 / $0200 the children's
                                            birthdays (they last a day); $1000 the turtle
                                            shell; $4000 a power berry eaten at home */
#define HM_FLAGS_6E              0x11F6E /* 16b story flags: $04 / $08 the second / first
                                            child; $10 no bed; $0200 a fence broke; $2000
                                            an egg is hatching; $4000 the clock; $8000 a
                                            tool back to the shed */
#define HM_FLAGS_70              0x11F70 /* 16b: $02 today's special day
                                            (HM_WEATHER_FLAGS bit 8); $04 the first
                                            spring or summer */
#define HM_FLAGS_72              0x11F72 /* 16b: the last of the story's words */
#define HM_FLAGS_74              0x11F74 /* 16b day flags: bit 5 the festival eggs
                                            vanish, bit 6 one was placed; events seen
                                            (the Starry Night) */
#define HM_FLAGS_76              0x11F76 /* 16b day flags */
#define HM_FLAGS_78              0x11F78 /* 16b: the fence pieces put up, a bit each */
#define HM_FLAGS_7A              0x11F7A /* 16b: the scene flags (SetSceneFlag) */

/* ── Records ───────────────────────────────────────────────────────────────────────────
 * Offsets inside a record (read through a pointer such as HM_ANIMAL_PTR or
 * HM_EVENT_SLOT), so they carry the record's name instead of HM_. */
#define ANIMAL_STATUS            0x00    /* 8b: the first byte of a cow's or a chicken's
                                            record. Cows: bit 0 it exists, 1 newborn, 2
                                            calf, 3 adult, 4 cranky, 5 sick, 6 pregnant,
                                            7 gave birth. Chickens: bit 0 it exists, 1
                                            egg, 2 chick, 3 adult, 4 hungry */
#define COW_DAILY                0x01    /* 8b: a cow's (HM_COW_DATA, 16 bytes each)
                                            flags of the day (bit 7 the potion) */
#define COW_MAP                  0x02    /* 8b: the map it is on */
#define COW_DAYS                 0x03    /* 8b: days as a calf, pregnant, sick or cranky */
#define COW_HAPPINESS            0x04    /* 8b */
#define COW_HITS                 0x05    /* 8b: times hit with a tool (to 10); at 10 it
                                            turns cranky after its meal (animals.c) */
#define COW_X                    0x08    /* 16b: its position */
#define COW_Y                    0x0A    /* 16b */
#define COW_NAME                 0x0C    /* 4 bytes: its name */
#define CHICKEN_MAP              0x01    /* 8b: a chicken's (HM_CHICKEN_DATA, 8 bytes
                                            each) map */
#define CHICKEN_DAYS             0x02    /* 8b: a counter: nights as an egg, as a chick,
                                            hungry */
#define CHICKEN_BREED            0x03    /* 8b: zero for white hens, including older diaries */
#define CHICKEN_X                0x04    /* 16b: its position */
#define CHICKEN_Y                0x06    /* 16b */
#define MOBJ_FLAGS               0x00    /* 8b: a map object's (HM_MAP_OBJECTS, 16 bytes
                                            each) flags: bit 0 in use, 1 drawn on the
                                            map, 2 kept off screen */
#define MOBJ_ROUTINE             0x01    /* 8b: its routine (table $81:A58B) */
#define MOBJ_STATE               0x02    /* 8b: its state */
#define MOBJ_ITEM                0x03    /* 8b: the item it is */
#define MOBJ_GOBJ                0x04    /* 16b: its game object */
#define MOBJ_SPRITE              0x06    /* 16b: its sprite */
#define MOBJ_SPRITE_SHOWN        0x08    /* 16b: the sprite shown now */
#define MOBJ_FLIP                0x0A    /* 16b: its flip */
#define MOBJ_X                   0x0C    /* 16b: its position */
#define MOBJ_Y                   0x0E    /* 16b */

enum {
  HM_EGG_ITEM = 0x14, HM_BROWN_EGG_ITEM = 0x5B, HM_REINFORCED_FENCE_ITEM = 0x5C,
  HM_PICKED_REINFORCED_FENCE = 0x5D, HM_ISA_BROWN = 1,
  HM_CHICKEN_PRICE = 100, HM_ISA_BROWN_PREMIUM = 10, HM_BROWN_EGG_PREMIUM = 2,
};
static inline uint8_t hm_base_item(uint8_t item)
{
  if (item == HM_BROWN_EGG_ITEM) return HM_EGG_ITEM;
  if (item == HM_REINFORCED_FENCE_ITEM) return 0x57;
  if (item == HM_PICKED_REINFORCED_FENCE) return 0x0F;
  return item;
}

enum {
  HM_FENCE_UPGRADE = 0x1FBE0, HM_FENCE_NOTICE = HM_FENCE_UPGRADE + 1,
  HM_STORED_STONE = HM_FENCE_UPGRADE + 2, HM_FENCE_MORNING = HM_FENCE_UPGRADE + 4,
  HM_FENCE_ORDERED = 1, HM_FENCE_WORKING, HM_FENCE_FINISHED,
  HM_FENCE_COST = 50, /* 500 G */
  HM_WOOD_FENCE_TILE = 0x05, HM_REINFORCED_FENCE_TILE = 0xA9,
  HM_LUMBER_STACK_X = 13 * 16, HM_LUMBER_STACK_Y = 16 * 16,
  HM_LUMBER_SIGN_COL = 15, HM_LUMBER_SIGN_ROW = 15, HM_LUMBER_SIGN_TILE = 0xD1,
  HM_FENCE_WORKER_X = HM_LUMBER_STACK_X + 38, HM_FENCE_WORKER_Y = HM_LUMBER_STACK_Y + 10,
  HM_FENCE_DIARY_BASE = 0x3A60, HM_FENCE_DIARY_STRIDE = 8, HM_FENCE_DIARY_MARK = 0x4653,
};

static inline bool hm_is_reinforced_fence_item(uint8_t item)
{
  return item == HM_REINFORCED_FENCE_ITEM || item == HM_PICKED_REINFORCED_FENCE;
}
static inline unsigned hm_chicken_price(bool brown)
{
  return HM_CHICKEN_PRICE + (brown ? HM_ISA_BROWN_PREMIUM : 0);
}
#define SLOT_IN_USE              0x00    /* 8b: an event slot's (CC slot, 64 bytes;
                                            events.c) first byte: bit 0 in use, bit 1
                                            passable */
#define SLOT_FLAGS               0x01    /* 8b: bit 0 has a sprite, 1 create the object,
                                            2 the sprite changed, 3 wanders, 4 frozen */
#define HM_HORSE_EVENT_SLOT      (0xB586 + 0x17 * 64)
#define HM_DOG_EVENT_SLOT        (0xB586 + 0x16 * 64)
#define SLOT_ANIM_ENTRY          0x02    /* 8b: the entry in its animation table (the way
                                            it faces) */
#define SLOT_STEP_X              0x03    /* 8b signed: its step */
#define SLOT_STEP_Y              0x04    /* 8b signed */
#define SLOT_STEP_DELAY          0x05    /* 8b: frames between steps (StepSlot reloads
                                            SLOT_STEP_TIMER from it) */
#define SLOT_STEP_TIMER          0x06    /* 8b: frames until the next step */
#define SLOT_WALK_STEPS          0x07    /* 8b: steps of a walk */
#define SLOT_STEPS_LEFT          0x08    /* 8b: steps left of this walk */
#define SLOT_RANGE_X             0x09    /* 8b: how far it may wander from home, across */
#define SLOT_RANGE_Y             0x0A    /* 8b: and down */
#define SLOT_WALK_DELAY          0x0B    /* 8b: a walk's frames between steps */
#define SLOT_PRESSED             0x0C    /* 8b: the player pressed A on it / talked to it
                                            (CollideEventObjects) */
#define SLOT_ROLL                0x0D    /* 8b: the last die roll (GetRNG) */
#define SLOT_STATE               0x0E    /* 8b: $E0 being sold, $E1 off the farm, $C2 in
                                            the barn; also the tile type ahead */
#define SLOT_FORCED_DIR          0x0F    /* 8b: the direction the script forces: 1 down,
                                            2 up, 4 right, 8 left */
#define SLOT_FRAMES              0x10    /* 16b: a frame counter (the wait) */
#define SLOT_OBJECT              0x12    /* 16b: its game object */
#define SLOT_ANIMATION           0x14    /* 16b: the object's animation (a byte x 64) */
#define SLOT_SPRITE              0x16    /* 16b: the object's sprite */
#define SLOT_LAST_SPRITE         0x18    /* 16b: the sprite last given to the object */
#define SLOT_X                   0x1A    /* 16b: its position */
#define SLOT_Y                   0x1C    /* 16b */
#define SLOT_HOME_X              0x1E    /* 16b: where its walks start (the middle of its
                                            area) */
#define SLOT_HOME_Y              0x20    /* 16b */
#define SLOT_SCRIPT              0x30    /* 16b: where its script is, */
#define SLOT_SCRIPT_BANK         0x32    /* 8b: and its bank */
#define SLOT_ANIM_TABLE          0x33    /* 16b: its standing animation table, $B3:<word> */
#define SLOT_WALK_TABLE          0x36    /* 16b: its walking animation table */
#define SLOT_NUMBER              0x3F    /* 8b: its own number */
#define COW_SLOT0                0x18    /* the event slot of cow n is $18 + n, */
#define CHICKEN_SLOT0            0x24    /* and chicken n's $24 + n (PlaceAnimalsOnMap,
                                            animals.c) */
/* Native livestock expansion. The original records and slots keep their addresses. */
enum {
  HM_LIVESTOCK_LIMIT = 20, HM_LIVESTOCK_WOOD = 400,
  HM_LIVESTOCK_COST = 500, /* money is stored in units of 10 G */
  HM_BARN_MAP = 0x27, HM_COOP_MAP = 0x28,
  HM_BARN_ROOM_TILES = 30, HM_COOP_ROOM_TILES = HM_LIVESTOCK_LIMIT + 4,
  HM_COOP_FEED_ROW = 2, HM_COOP_FEED_FIRST = 2, HM_COOP_EXIT_ROW = 13,
  HM_COOP_INCUBATOR_COLUMN = HM_COOP_ROOM_TILES - 2,
  HM_COOP_INCUBATOR_UPPER = 7, HM_COOP_INCUBATOR_LOWER = 11,
  HM_BARN_MATERNITY_STALLS = 2, HM_BARN_LEFT_MATERNITY_COLUMN = 17,
  HM_COW_LEFT_MATERNITY = 0x40, /* in COW_DAILY */
  HM_BARN_LEFT_PEN_SHIFT = 2,
  HM_LIVESTOCK_COOP_SHIFT = 4 * 16, HM_LIVESTOCK_WING = 14 * 16,
  HM_LIVESTOCK_EAST_FENCE = 40, HM_LIVESTOCK_COOP_PORCH = 23 * 64 + 32,
  HM_LIVESTOCK_COOP_DOOR = 21 * 64 + 32,
  HM_BASE_COWS = 12, HM_BASE_HENS = 13,
  HM_BASE_EVENT_SLOTS = 0x31, HM_EXTRA_HEN_SLOT = 0x39, HM_EXPANDED_EVENT_SLOTS = 0x42,
  HM_LIVESTOCK_DATA = 0x1E800, HM_LIVESTOCK_STATUS = HM_LIVESTOCK_DATA,
  HM_LIVESTOCK_FARM_BUILT = HM_LIVESTOCK_DATA + 1,
  HM_LIVESTOCK_NIGHTS = HM_LIVESTOCK_DATA + 2,
  HM_LIVESTOCK_NOTICE = HM_LIVESTOCK_DATA + 3,
  HM_EXTRA_COWS = HM_LIVESTOCK_DATA + 4, HM_EXTRA_HENS = HM_EXTRA_COWS + 8 * 16,
  HM_EXTRA_EGGS = HM_EXTRA_HENS + 8 * 8, HM_EXTRA_FEED = HM_EXTRA_EGGS + 2,
  HM_EXTRA_HAND_FEED = HM_EXTRA_FEED + 4,
  HM_EXTRA_TIMERS = HM_EXTRA_HAND_FEED + 2,
  HM_EXTRA_INCUBATOR_HEN = 0x1E8F0,
  HM_LIVESTOCK_NOTICE_QUEUED = 0x1E8F8,
  HM_TEST_HEN_NAMES = 0x1E900, HM_EXPANDED_HEN_SLOTS = HM_LIVESTOCK_LIMIT + 2,
  HM_MEDICINE_EXTRA = 0x1E916, HM_MEDICINE_BUY,
  HM_HELPER_FROZEN_DAY, HM_HELPER_FROZEN_PLAN = HM_HELPER_FROZEN_DAY+2,
  HM_HELPER_SICK_NOTICE = HM_HELPER_FROZEN_PLAN+2, HM_CLOCK_FRACTION,
  HM_EXTRA_EVENTS = 0x1E940, HM_EXTRA_INCUBATOR_EVENT = 0x1EFA0,
  HM_LIVESTOCK_DIARY_BYTES = HM_EXTRA_FEED - HM_LIVESTOCK_DATA,
  HM_LIVESTOCK_DIARY_BASE = 0x2000, HM_LIVESTOCK_DIARY_STRIDE = 0x100,
  HM_LIVESTOCK_DIARY_MARK = 0x4C58, HM_LIVESTOCK_BUILDING = 0x58, HM_LIVESTOCK_EXPANDED = 0x59,
  HM_LIVESTOCK_WORK_DAYS = 3
};
enum {
  HM_PAINT_CAN = 0x1A3E0,
  HM_PAINT_WALLS = HM_PAINT_CAN + 1, HM_PAINT_PARTS = 4,
  HM_PAINT_PENDING = HM_PAINT_WALLS + HM_PAINT_PARTS,
  HM_PAINT_LEGACY_CANS = HM_PAINT_PENDING + 1,
  HM_PAINT_BUILDINGS = HM_PAINT_LEGACY_CANS + 2,
  HM_PAINT_SECTIONS = HM_PAINT_BUILDINGS + 3,
  HM_PAINT_BARN_LEFT = 0, HM_PAINT_BARN_DOOR, HM_PAINT_BARN_RIGHT,
  HM_PAINT_COOP_LEFT, HM_PAINT_COOP_DOOR, HM_PAINT_COOP_RIGHT,
  HM_PAINT_HORSE, HM_PAINT_SILO,
  HM_PAINT_SHED_LEFT, HM_PAINT_SHED_DOOR, HM_PAINT_SHED_RIGHT,
  HM_PAINT_BARN_WING_FIRST, HM_PAINT_BARN_WING_MIDDLE, HM_PAINT_BARN_WING_LAST,
  HM_PAINT_COOP_MIDDLE, HM_PAINT_COOP_END, HM_PAINT_SECTION_COUNT,
  HM_PAINT_OWNED = HM_PAINT_SECTIONS + HM_PAINT_BARN_WING_FIRST,
  HM_PAINT_OWNED_BYTES = 3,
  HM_PAINT_WING = HM_PAINT_OWNED + HM_PAINT_OWNED_BYTES,
  HM_PAINT_END = HM_PAINT_WING + 3,
  /* Preserve old state offsets and the adjacent farm extension flags. */
  HM_PAINT_EXTRA = HM_PAINT_CAN - 4, HM_PAINT_OWNED_HIGH = HM_PAINT_EXTRA + 2,
  HM_PAINT_BARE_WOOD = 0xFF,
  HM_PAINT_COLORS = 36,
  HM_PAINT_SHELF_X = 48, HM_PAINT_SHELF_Y = 144, HM_PAINT_SHELF_BIT = 0x10,
  HM_PAINT_DIARY_BASE = 0x3A20, HM_PAINT_DIARY_STRIDE = 32, HM_PAINT_DIARY_MARK = 0x5043,
  HM_PAINT_OLD_DIARY_BASE = 0x3A00, HM_PAINT_OLD_DIARY_STRIDE = 16,
};
static inline uint64_t hm_paint_color_bit(unsigned color)
{
  return color && color <= HM_PAINT_COLORS ? UINT64_C(1) << (color - 1) : 0;
}

/* Native workshop annex. Shelf order is independent of the selected tool.
   Keep extra colors in older diaries accessible if the expansion is disabled. */
extern bool g_hm_big_shed, g_hm_cottage_on;
enum {
  HM_WORKSHOP = 0x1F800, HM_SHELF = HM_WORKSHOP, HM_SHELF_SLOTS = 5,
  HM_SACK_STAGE = HM_SHELF + 4, HM_SACK_DATE, HM_SACK_WORN = HM_SACK_DATE+2,
  HM_SACK_HAY, HM_WORKSHOP_END, HM_VISIT_WAIT=HM_WORKSHOP_END, HM_PAINT_SWAP, HM_VISIT_TICK, HM_VISIT_X, HM_VISIT_Y=HM_VISIT_X+2,
  HM_MORNING_QUEUE=HM_VISIT_Y+2, HM_MORNING_GRACE,
  HM_NEXT_VISITOR, HM_NEXT_GROUP, HM_NEXT_INTERACTION=HM_NEXT_GROUP+6, HM_SHELF_FIFTH, HM_MORNING_WORK, HM_STAMINA_FRACTION, HM_STAMINA_RATE,
  HM_SACK_POSE, HM_SACK_NOTICE, HM_MILO_STATE, HM_MORNING_END=HM_MILO_STATE+2,
  SACK_FILL=2, SACK_SERVE, SACK_PICK, SACK_STORE, SACK_GUIDE, SACK_GUIDE_OPEN,
  SACK_LEGACY=1, SACK_HAND, SACK_PACK,
  HM_TOOL_HAY_BAG=0x1b, /* native tool, outside the 26 ROM table entries */
  MORNING_CREW=1, MORNING_HIRE, MORNING_BAG, MORNING_ORIGINAL, MORNING_PORCH, MORNING_MESSENGER,
  MORNING_WALK,
  HM_SACK_ANNOUNCED=1, HM_SACK_BOUGHT=2, HM_SACK_GIFTED=3, HM_SACK_CAPACITY=12,
  HM_WORKSHOP_DIARY=0x3A80, HM_WORKSHOP_STRIDE=16
};
/* Keep all original WRAM offsets, including the bag and visitors in quick
 * states. The fifth can uses a spare byte at the end of the diary record. */
static inline unsigned hm_shelf_slot(unsigned index)
{
  return index<4 ? HM_SHELF+index : HM_SHELF_FIFTH;
}

static inline void hm_set_paint_owned(uint8_t *ram, uint64_t owned)
{
  for (unsigned i=0;i<HM_PAINT_OWNED_BYTES;i++)
    ram[HM_PAINT_OWNED+i]=(uint8_t)(owned>>(8*i));
  hm_wr16(ram,HM_PAINT_OWNED_HIGH,(uint16_t)(owned>>24));
}

static inline uint64_t hm_all_paint_owned(const uint8_t *ram)
{
  uint64_t owned = ram[HM_PAINT_OWNED] | (uint32_t)ram[HM_PAINT_OWNED + 1] << 8 |
                   (uint32_t)ram[HM_PAINT_OWNED + 2] << 16;
  owned |= (uint64_t)ram[HM_PAINT_OWNED_HIGH] << 24 | (uint64_t)ram[HM_PAINT_OWNED_HIGH + 1] << 32;
  owned &= (UINT64_C(1) << HM_PAINT_COLORS) - 1;
  if (owned) return owned;

  /* Migrate the active color, the two old cans and colors still on buildings. */
  for (unsigned at = HM_PAINT_CAN; at < HM_PAINT_OWNED; at++)
    if (at != HM_PAINT_PENDING) owned |= hm_paint_color_bit(ram[at]);
  return owned;
}

static inline uint64_t hm_paint_owned(const uint8_t *ram)
{
  if (!g_hm_big_shed) return hm_all_paint_owned(ram);
  uint64_t mask=0;
  for (int i=0;i<HM_SHELF_SLOTS;i++) mask|=hm_paint_color_bit(ram[hm_shelf_slot(i)]);
  return mask;
}

static inline bool hm_paint_shelf_full(const uint8_t *ram)
{
  for (unsigned i=0;i<HM_SHELF_SLOTS;i++)
    if (!ram[hm_shelf_slot(i)]) return false;
  return true;
}

static inline void hm_arrange_paints(uint8_t *ram)
{
  uint64_t all=hm_all_paint_owned(ram), shown=0;
  for (int i=0;i<HM_SHELF_SLOTS;i++) {
    uint64_t bit=hm_paint_color_bit(ram[hm_shelf_slot(i)]);
    if (!(bit&all) || (shown&bit)) ram[hm_shelf_slot(i)]=0;
    else shown|=bit;
  }
  unsigned active=ram[HM_PAINT_CAN];
  for (int i=0;i<HM_SHELF_SLOTS;i++) {
    if (ram[hm_shelf_slot(i)]) continue;
    unsigned color=active;
    if (!(hm_paint_color_bit(active)&all&~shown))
      for (color=1;color<=HM_PAINT_COLORS && !(hm_paint_color_bit(color)&all&~shown);color++) {}
    if (color>HM_PAINT_COLORS) break;
    ram[hm_shelf_slot(i)]=color;
    shown|=hm_paint_color_bit(color);
  }
  if (shown && !(hm_paint_color_bit(active)&shown)) ram[HM_PAINT_CAN]=ram[HM_SHELF];
}

typedef struct { unsigned x0, y0, x1, y1; } HmPaintRect;
static inline unsigned hm_farm_paint_offset(unsigned section)
{
  if (section >= HM_PAINT_COOP_MIDDLE) return HM_PAINT_EXTRA + section - HM_PAINT_COOP_MIDDLE;
  return section < HM_PAINT_BARN_WING_FIRST ? HM_PAINT_SECTIONS + section
      : HM_PAINT_WING + section - HM_PAINT_BARN_WING_FIRST;
}

static inline unsigned hm_farm_paint_color(const uint8_t *ram, unsigned section)
{
  unsigned color = ram[hm_farm_paint_offset(section)];
  if (section >= HM_PAINT_BARN_WING_FIRST) {
    if (color) return color == HM_PAINT_BARE_WOOD ? 0 : color;
    bool coop = section >= HM_PAINT_COOP_MIDDLE;
    color = ram[hm_farm_paint_offset(coop ? HM_PAINT_COOP_RIGHT : HM_PAINT_BARN_RIGHT)];
    return color ? color : ram[HM_PAINT_BUILDINGS + coop];
  }
  if (!color) {
    if (section <= HM_PAINT_COOP_RIGHT)
      return ram[HM_PAINT_BUILDINGS + (section >= HM_PAINT_COOP_LEFT)];
    if (section >= HM_PAINT_SHED_LEFT)
      return ram[HM_PAINT_BUILDINGS + 2];
  }
  return color;
}

static inline HmPaintRect hm_paint_building_rect(const uint8_t *ram, unsigned section)
{
  unsigned wing = ram[HM_LIVESTOCK_STATUS] == HM_LIVESTOCK_EXPANDED ? HM_LIVESTOCK_COOP_SHIFT : 0;
  switch (section) {
  case HM_PAINT_BARN_LEFT:  return (HmPaintRect){288, 314, 316, 352};
  case HM_PAINT_BARN_DOOR:  return (HmPaintRect){316, 314, 340, 352};
  case HM_PAINT_BARN_RIGHT: return (HmPaintRect){340, 313, 368, 352};
  case HM_PAINT_BARN_WING_FIRST:  return wing ? (HmPaintRect){368, 313, 388, 352} : (HmPaintRect){0};
  case HM_PAINT_BARN_WING_MIDDLE: return wing ? (HmPaintRect){388, 313, 408, 352} : (HmPaintRect){0};
  case HM_PAINT_BARN_WING_LAST:   return wing ? (HmPaintRect){408, 313, 432, 352} : (HmPaintRect){0};
  case HM_PAINT_COOP_LEFT:  return (HmPaintRect){432 + wing, 321, 444 + wing, 352};
  case HM_PAINT_COOP_DOOR:  return (HmPaintRect){444 + wing, 321, 468 + wing, 352};
  case HM_PAINT_COOP_RIGHT: return (HmPaintRect){468 + wing, 321, wing ? 552 : 496, 352};
  case HM_PAINT_COOP_MIDDLE: return wing ? (HmPaintRect){552, 321, 572, 352} : (HmPaintRect){0};
  case HM_PAINT_COOP_END: return wing ? (HmPaintRect){572, 321, 592, 352} : (HmPaintRect){0};
  case HM_PAINT_SHED_LEFT:  return (HmPaintRect){384, 450, 412, 480};
  case HM_PAINT_SHED_DOOR:  return (HmPaintRect){412, 450, 436, 480};
  case HM_PAINT_SHED_RIGHT: return (HmPaintRect){436, 450, 464, 480};
  case HM_PAINT_HORSE:      return (HmPaintRect){256, 312, 288, 336};
  case HM_PAINT_SILO:       return (HmPaintRect){368 + wing, 302, 432 + wing, 365};
  default:                 return (HmPaintRect){0};
  }
}
enum {
  HM_LIVESTOCK_PLOT_LEGACY = 3, HM_LIVESTOCK_PLOT_PENDING = 4,
  HM_LIVESTOCK_PLOT_READY = 5,
  HM_COTTAGE_COL = 7, HM_COTTAGE_ROW = 3, HM_COTTAGE_W = 5, HM_COTTAGE_H = 5,
  HM_SHED_SIDE_DOOR = 29*64 + 19, HM_COTTAGE_LANE = 4, HM_COTTAGE_FENCE_ROW = 13, HM_COTTAGE_FENCE_CHECKED = 0x80, HM_COTTAGE_ENTRY = 1, HM_OLD_COTTAGE_DOOR = 28*64 + 32,
  HM_COTTAGE_START = HM_COTTAGE_ROW * 64 + HM_COTTAGE_COL,
  HM_COTTAGE_SIGN = HM_COTTAGE_START + HM_COTTAGE_H*64 + HM_COTTAGE_W-1,
  HM_COTTAGE_DOOR = HM_COTTAGE_START + (HM_COTTAGE_H-1)*64 + HM_COTTAGE_ENTRY,
  HM_COTTAGE_X = (HM_COTTAGE_COL + HM_COTTAGE_ENTRY)*16 + 8,
  HM_COTTAGE_Y = (HM_COTTAGE_ROW + HM_COTTAGE_H)*16 + 8,
  HM_COTTAGE_ROOM = 0x2B, HM_COTTAGE_INSIDE = 0x1FBE5,
  HM_HELPER_STATUS = 0x1FBE6, HM_HELPER_STEP, HM_HELPER_TICK, HM_HELPER_JOB,
  /* Seven ordered pairs, followed by the helper's earned upgrades. */
  HM_HELPER_PLAN = 0x1E920, HM_HELPER_TOOLS = HM_HELPER_PLAN + 14, HM_HELPER_PLAN_SIZE = 15,
  HM_HELPER_TODAY = HM_HELPER_TOOLS + 1, HM_HELPER_DONE = HM_HELPER_TODAY + 2,
  HM_HELPER_FIRST_DAY = 10,
  HM_HELPER_HIRED = 1, HM_HELPER_DECLINED = 2, HM_HELPER_PENDING = 3, HM_HELPER_TOMORROW = 4
};
enum {
  HM_BARN_SAW_WORKER_X = 284, HM_BARN_SAW_WORKER_Y = 346,
  HM_LUMBER_STACK_APPROACH_X = 232, HM_LUMBER_STACK_APPROACH_Y = 278,
  HM_BARN_WORKER_DOOR_X = 328, HM_BARN_WORKER_DOOR_Y = 363, HM_BARN_WORKER_PATH_Y = 374
};
static inline int hm_farm_day(const uint8_t *ram)
{
  return ram[HM_YEAR]*120+ram[HM_SEASON]*30+ram[HM_DAY];
}

/* Before the visit, diaries encode hire day + 1. Keep that format for
   pending visits in existing saves. After the visit this is the announcement day.
   Older diaries with Milo already hired have no date and qualify immediately. */
static inline bool hm_sack_visit_due(const uint8_t *ram)
{
  if (!g_hm_big_shed || !g_hm_cottage_on || ram[HM_HOUR]<6 || ram[HM_HOUR]>=12) return false;
  if (ram[HM_SACK_STAGE]==HM_SACK_BOUGHT) return true;
  int marker=hm_rd16(ram,HM_SACK_DATE);
  return !ram[HM_SACK_STAGE] && ram[HM_HELPER_STATUS]==HM_HELPER_HIRED &&
         (!marker || hm_farm_day(ram)>=(marker-1)+5);
}

static inline bool hm_inventor_scene(const uint8_t *ram)
{
  return ram[HM_MAP_ID]<4 && (ram[HM_VISIT_TICK] || ram[HM_MORNING_QUEUE]==MORNING_WALK);
}

/* Restore the extra item without changing a regular tool, including in
   older saves where the player could wear a bag with both slots full. */
static inline void hm_restore_sack_slot(uint8_t *ram)
{
  unsigned saved=ram[HM_SACK_WORN];
  ram[HM_SACK_WORN]=0;
  if (!g_hm_big_shed || ram[HM_SACK_STAGE]<HM_SACK_BOUGHT || !saved || saved>SACK_PACK ||
      ram[HM_TOOL_SELECTED]==HM_TOOL_HAY_BAG || ram[HM_TOOL_BACKPACK]==HM_TOOL_HAY_BAG) return;
  unsigned slot=(saved==SACK_PACK || (saved==SACK_LEGACY && ram[HM_TOOL_SELECTED])) ?
                HM_TOOL_BACKPACK : HM_TOOL_SELECTED;
  if (!ram[slot]) ram[slot]=HM_TOOL_HAY_BAG;
}

static inline bool hm_sack_guide(const uint8_t *ram)
{
  return g_hm_big_shed && ram[HM_MAP_ID]==0x26 && ram[HM_SACK_STAGE]>=HM_SACK_BOUGHT;
}

/* The inventor's second bag is a separate delivery. Disabling the annex
   never grants a bag and does not erase the gift from the diary. */
static inline bool hm_helper_has_sack(const uint8_t *ram)
{
  return g_hm_big_shed && ram[HM_SACK_STAGE]==HM_SACK_GIFTED;
}

static inline bool hm_sack_on_sale(const uint8_t *ram)
{
  return g_hm_big_shed && ram[HM_SACK_STAGE]==HM_SACK_ANNOUNCED &&
         hm_farm_day(ram)-hm_rd16(ram,HM_SACK_DATE)>=3;
}

static inline bool hm_helper_visit_due(const uint8_t *ram)
{
  return g_hm_cottage_on && ram[HM_HOUR]>=6 && ram[HM_HOUR]<17 &&
         (ram[HM_HELPER_STATUS]==HM_HELPER_PENDING ||
          (!ram[HM_HELPER_STATUS] && hm_farm_day(ram)==HM_HELPER_FIRST_DAY));
}

static inline bool hm_livestock_working(const uint8_t *ram)
{
  return ram[HM_LIVESTOCK_STATUS] == HM_LIVESTOCK_BUILDING && ram[HM_LIVESTOCK_NIGHTS] != 0;
}
static inline bool hm_livestock_expanded(const uint8_t *ram)
{
  return ram[HM_LIVESTOCK_STATUS] == HM_LIVESTOCK_EXPANDED;
}
static inline unsigned hm_livestock_limit(const uint8_t *ram)
{
  return hm_livestock_expanded(ram) ? HM_LIVESTOCK_LIMIT : HM_BASE_COWS;
}
static inline unsigned hm_chicken_slots(const uint8_t *ram)
{
  return hm_livestock_expanded(ram) ? HM_EXPANDED_HEN_SLOTS : HM_BASE_HENS;
}
static inline unsigned hm_cow_record(unsigned n)
{
  return n < HM_BASE_COWS ? HM_COW_DATA + n * 16 : HM_EXTRA_COWS + (n - HM_BASE_COWS) * 16;
}
static inline unsigned hm_chicken_record(unsigned n)
{
  if (n == HM_LIVESTOCK_LIMIT + 1) return HM_EXTRA_INCUBATOR_HEN;
  return n < HM_BASE_HENS ? HM_CHICKEN_DATA + n * 8 : HM_EXTRA_HENS + (n - HM_BASE_HENS) * 8;
}
static inline unsigned hm_livestock_event(bool cow, unsigned n)
{
  if (cow) return n < HM_BASE_COWS ? COW_SLOT0 + n : HM_BASE_EVENT_SLOTS + n - HM_BASE_COWS;
  return n < HM_BASE_HENS ? CHICKEN_SLOT0 + n : HM_EXTRA_HEN_SLOT + n - HM_BASE_HENS;
}
static inline unsigned hm_livestock_index(bool cow, unsigned event)
{
  if (cow) return event < HM_BASE_EVENT_SLOTS ? event - COW_SLOT0 : HM_BASE_COWS + event - HM_BASE_EVENT_SLOTS;
  return event < HM_EXTRA_HEN_SLOT ? event - CHICKEN_SLOT0 : HM_BASE_HENS + event - HM_EXTRA_HEN_SLOT;
}
static inline unsigned hm_event_count(const uint8_t *ram)
{
  return hm_livestock_expanded(ram) ? HM_EXPANDED_EVENT_SLOTS : HM_BASE_EVENT_SLOTS;
}
/* Keep the corners clear too: a bird can straddle two map cells. */
static inline bool hm_cottage_approach(int x,int y)
{
  int lane=HM_COTTAGE_LANE*16+8;
  return (x>lane-16 && x<lane+16 && y>152 && y<408) ||
         (x>lane-32 && x<=lane-16 && y>296 && y<376) ||
         (x>lane-16 && x<HM_COTTAGE_X+16 && y>152 && y<184) ||
         (x>HM_COTTAGE_X-16 && x<HM_COTTAGE_X+16 && y>HM_COTTAGE_Y-16 && y<184) ||
         (x>lane-16 && x<152 && y>376 && y<408);
}

static inline bool hm_cottage_picture(const uint8_t *ram)
{
  return ram[HM_MAP_WIDTH]==1 && (ram[HM_COTTAGE_INSIDE]==2 ||
         (ram[HM_COTTAGE_INSIDE] && ram[HM_MAP_ID]==HM_COTTAGE_ROOM &&
          !(ram[HM_WEATHER_FLAGS+1]&0x40)));
}

static inline unsigned hm_event_address(unsigned event)
{
  /* The second incubator was added after the 16 extra animal slots.
   * Keep old object addresses and pending sprite uploads intact. */
  if (event == HM_EXPANDED_EVENT_SLOTS - 1) return HM_EXTRA_INCUBATOR_EVENT;
  return event < HM_BASE_EVENT_SLOTS ? 0xB586 + event * 64 : HM_EXTRA_EVENTS + (event - HM_BASE_EVENT_SLOTS) * 64;
}
static inline unsigned hm_livestock_timer(bool cow, unsigned n)
{
  if (cow) return n < HM_BASE_COWS ? HM_COW_TIMERS + n * 2 : HM_EXTRA_TIMERS + (n - HM_BASE_COWS) * 2;
  return n < HM_BASE_HENS ? HM_CHICKEN_TIMERS + n * 2 : HM_EXTRA_TIMERS + 16 + (n - HM_BASE_HENS) * 2;
}

#define GOBJ_STATUS              0x00    /* 16b: a game object's (HM_GAME_OBJECTS)
                                            status: GOBJ_IN_USE, or 0 = free */
#define GOBJ_SPRITE              0x02    /* its sprite number */
#define GOBJ_FLIP                0x04    /* its flip: bit 6 across, bit 7 up-down */
#define GOBJ_PARAM               0x06    /* copied from HM_OBJ_PARAM */
#define GOBJ_X                   0x08    /* 16b: its position */
#define GOBJ_Y                   0x0A    /* 16b */
#define GOBJ_FIRST_FRAME         0x0C    /* the sprite's entry: its first frame */
#define GOBJ_NEXT_FRAME          0x0E    /* the frame to show after this one */
#define GOBJ_PIECE_LIST          0x10    /* the address of the frame's piece list */
#define GOBJ_TIMER               0x12    /* 8b: frames left on this frame ($FE free, $FF
                                            for ever) */
#define GOBJ_PIECE_COUNT         0x13    /* 8b: how many pieces */
#define GOBJ_PIECE_SLOTS         0x14    /* 16 bytes: one per piece, its graphics slot
                                            ($FF = queued) */
#define GOBJ_SIZE                0x24    /* the size of a game object's record (36 bytes) */
#define GOBJ_MAX                 0x28    /* how many there are (40) */
#define GOBJ_EXPANDED_MAX        56      /* both expanded herds can be outdoors */
#define GOBJ_IN_USE              0x7777  /* GOBJ_STATUS's value for an object in use */
#define HM_OBJ_PIECE_CACHE       0x10F00 /* graphics slot for each OBJ piece ($FF if unloaded) */

/* ── Tables in the ROM ─────────────────────────────────────────────────────────────────
 * The bus addresses of ROM tables that several files read (not RAM, so no
 * HM_). The name in HM-Decomp is in brackets. */
#define DMA_CHANNEL_BITS         HM_ROM(0x808B3C) /* 8 bytes: 1 << the channel */
#define MAPS_GRAPHICS_TABLE      HM_ROM(0x80AA7C) /* a word per map: its graphics
                                             (Maps_Graphics_Table) */
#define DOOR_TABLE               HM_ROM(0x80B6F5) /* the doors: the destination map, the map
                                             animation, when it is shut, where the player
                                             arrives (the DOOR_* fields of
                                             playerstate.c); interact.c reads its opening
                                             hours (Unk_Table13) */
#define SHED_ITEM_TABLE          HM_ROM(0x81BE0F) /* 8 bytes per item: +6 its byte in
                                             HM_SHED_ITEMS, +7 its bit; also the shed's
                                             list */
#define FEED_BOX_BITS            HM_ROM(0x82A571) /* a word per feed box: its bit (1 << n) in
                                             HM_COW_TROUGHS / HM_CHICKEN_TROUGHS
                                             (Cow_Feed_Flags) */
#define PICK_UP_ITEMS            HM_ROM(0x82CFB4) /* per tile type x 4 + the season: the item
                                             picked up there (DATA8_82CFB4) */
#define NAME_LETTER_AT           HM_ROM(0x82EB4D) /* the names screen: the VRAM place of each
                                             letter (DATA16_82EB4D) */
#define CHICKEN_PLACES           HM_ROM(0x83CA10) /* 4 bytes per chicken (nest): x, y in the coop
                                             (DATA16_83CA10) */
#define COW_PLACES               HM_ROM(0x83CA44) /* 4 bytes per cow: x, y in the barn
                                             (Table_CowsSpawnPos) */
