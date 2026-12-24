"""Exercise Milo with a user's ROM and a daytime farm quick state (slot 1).
Run from the project root with python native/tests/milo.py GAME.smc GAME.st1.
Only copies in a temporary directory are modified.
"""
import argparse
from pathlib import Path
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory


def xy(x, y):
    return struct.pack("<HH", x, y).hex()


def position(ram, offset):
    return struct.unpack_from("<HH", ram, offset)


def stock(ram, address):
    return struct.unpack_from("<H", ram, address)[0]


def tile(x, y):
    return 0x9b6 + 64*y + x


def setup(x, y, hire=False, age=21, construction=False, day=5, hired_on=None, delivery=False):
    # Clear livestock and pending visits in the disposable state, then
    # reload the farm so the engine spawns the real dog and horse actors.
    script = "turbo on\nwait 120\nload 1\nwait 40\npoke 11f0a 0000\n"
    for at in (0xc1c6, 0xc206, 0xc246, 0xc286, 0xc2c6, 0x1e804, 0x1e844, 0x1e884):
        script += f"poke {at:x} {'00'*64}\n"
    script += f"poke 11f18 000001{day:02x}06000000\npoke 11f35 02\npoke 11f70 0100\n"
    script += f"poke 11f32 {age:02x}\npoke 11f64 c001{'80' if construction else '00'}00a101\n"
    marker = 0 if hired_on is None else hired_on+1
    status = 1 if hired_on is not None else 0 if hire else 2
    script += f"poke 1f804 00{struct.pack('<H',marker).hex()}\npoke 1fbe6 {status:02x}0000\n"
    if delivery:
        script += "poke 11f5a 0280\n"
    script += "poke 98b 00\npoke 17d " + xy(x, y) + "\npoke 196 0040\n"
    return script + ("wait 145\n" if hire else "wait 260\n")


def visit(run, dog, horse, age=21, construction=False, decline=False):
    s = setup(136, 344, True, age, construction, day=10)
    s += f"poke bb20 {xy(*dog)}\npoke 11f2c {xy(*dog)}\npoke bb60 {xy(*horse)}\n"
    advance = "press a 4\nwait 16\n"
    s += "wait 84\ndump lane\n" + advance*27 + "dump offer\n"
    if decline:
        s += "press down 4\nwait 12\n"
    get = run(s + advance*5 + "dump leaving\n" + advance*50 + "dump done\n")
    lane = get("lane")
    assert lane[0xbb06] & lane[0xbb46] & 1
    assert position(lane, 0xbb20) != dog and position(lane, 0xbb60) != horse
    assert get("offer")[0x1fbe7] == 1
    b = get("done")
    if decline:
        # The original random 6 am visitor (group $23) can take over and
        # return the player to the porch once Milo has left the farm.
        leaving = get("leaving")
        assert position(leaving, 0xd6) == (136, 424)
        assert position(b, 0xd6) == (136, 344 if b[0x1f814] == 0x23 else 424)
    else:
        assert position(b, 0xd6) == (136, 168)
    assert b[0x1fbe6:0x1fbe8] == bytes((2 if decline else 1, 0))
    assert stock(b, 0x1f805) == (0 if decline else 11)
    if not decline:
        assert position(b, 0x1fbea) == (136, 136)


def work(x, y, tx, ty, gold=False, job=3):
    # Start at a cell centre in COLLECT on the 69-column extended farm.
    return ("poke 1e934 0000000000000000\n"
            f"poke 1e92e {'9f' if gold else '80'}\npoke 11f02 00\npoke 921 00000000\n"
            f"poke 1fbe6 010500{job:02x}{xy(x*16+8,y*16+8)}"
            f"{struct.pack('<H',ty*69+tx).hex()}020000000000050000000000000000\n")


def roof(run):
    s = setup(88, 136) + work(6, 3, 12, 3, True)
    get = run(s + "".join(f"dump roof{i}\nwait 4\n" for i in range(29)))
    points = [position(get(f"roof{i}"), 0x1fbea) for i in range(29)]
    assert points[0][0] < 112 and points[-1][0] >= 192
    assert all(not (112 <= x < 192 and 48 <= y < 128) for x, y in points)


# Name, original tile, regular pose, upgraded pose, approach cell, job
CASES = (
    ("cut", 3, 0x52, 0x48, (14, 6), 3),
    ("stone", 4, 0x58, 0x84, (15, 5), 3),
    ("rock", 13, 0x5b, 0x87, (17, 7), 3),
    ("stump", 9, 0x5d, 0x81, (16, 8), 3),
    ("water", 0x1e, 0x6b, 0x47, (16, 6), 0),
)


def tools(run):
    # Free a patch and force a different side for each target. The rock
    # and stump can only be hit on their rightmost or bottom quarters.
    s = setup(88, 136) + "poke 1fbe2 0000\npoke 11f0c 0000\n"
    for y in range(4, 9):
        s += f"poke {tile(13,y):x} 02020202020202\n"
    for gold in (False, True):
        for name, value, _, _, pos, job in CASES:
            tag = name + str(int(gold))
            s += f"poke {tile(15,6):x} {value:02x}\n"
            big = value in (9, 13)
            if big:
                s += f"poke {tile(16,6):x} {value+1:02x}\npoke {tile(15,7):x} {value+2:02x}{value+3:02x}\n"
            s += work(*pos, 15, 6, gold, job) + f"wait 10\ndump {tag}start\n"
            if big and not gold:
                s += f"wait 226\ndump {tag}fifth\nwait 40\n"
            else:
                # On the farmer's frame 24 only the sound is due. Wait for
                # the final sprite (and the nine steps for area tools).
                delay = (80 if gold else 59) if job == 0 else 74 if gold and name == "cut" else 44
                s += f"wait 21\ndump {tag}mid\nwait {delay-21}\n"
            s += f"dump {tag}end\npoke 1fbe6 02000000\n"
    # Replace a rock with a plant before contact. No duplicate credit
    # or damage to the new crop, even while the swing finishes.
    s += f"poke {tile(15,6):x} 04\n" + work(15, 5, 15, 6)
    s += f"wait 32\npoke {tile(15,6):x} 1e\nwait 18\ndump changed\n"
    get = run(s)
    assert get("changed")[tile(15, 6)] == 0x1e
    assert stock(get("changed"), 0x1fbe2) == 14
    for gold in (False, True):
        for name, value, regular, upgraded, _, _ in CASES:
            tag = name + str(int(gold))
            assert get(tag+"start")[0x1fbfa] == (upgraded if gold else regular), tag
            if not gold and name in ("rock", "stump"):
                assert get(tag+"fifth")[0x1fbfc] == 5, tag
            else:
                assert get(tag+"mid")[tile(15, 6)] == value, tag
            b = get(tag+"end")
            assert b[tile(15, 6)] == (0x1f if name == "water" else 2), tag
        assert stock(b, 0x1fbe2) == (14 if gold else 7)
        assert stock(b, 0x11f0c) == (12 if gold else 6)



# Daylight colours after the game's RGB555 conversion.
MILO_CUT = dict(zip("smyl#", map(bytes.fromhex, ("844218", "bd7318", "efad29", "ffde7b", "313129"))))


def check_cut(root, get, name, dx, dy, pattern, mirror=False, farm=True):
    """Check the contour and parting relative to the head, even under a tool."""
    ram = get(name)
    x, y = position(ram, 0x1fbea)
    if farm:
        y -= stock(ram, 0x13e)
    width, pixels = picture(root, name)
    for i, mark in enumerate(pattern):
        px = x-1-dx-i if mirror else x+dx+i
        offset = 3*((y+dy)*width+px)
        rgb = pixels[offset:offset+3]
        assert rgb == MILO_CUT[mark], (name, dx+i, dy, mark, rgb.hex())


def tool_pixels(root, get):
    # The sickle covers different parts of the head during the swing.
    # The unobstructed silhouette should translate by exactly one pixel.
    for face in (2, 3):
        for phase, shift in (("pose", 0), ("return", 1)):
            tag = f"m1_0_{face}{phase}"
            for row, pattern in enumerate(("##myyyyym#", "#myyyyylyym#", "#myyllyyllym#",
                                           "myyllyyyylym#", "mmyyymmyymym#", "#smmymsym")):
                dx = -4 if row == 0 else -5
                check_cut(root, get, tag, dx+shift, row-15, pattern, face == 3)
    check_cut(root, get, "hammer", -6, -10, "myllyyylllym#")

    # Wood also occurs in the farmer's hair. Check the rendered side
    # handles and the hammer at impact, below the hands. The brown
    # pixels above the left shoulder were the farmer's ponytail.
    cases = [
        ("m1_0_0pose", [(-8, -7), (-7, -6), (-6, -5)]),
        ("m1_1_0pose", [(-8, -7), (-7, -6), (-6, -5)]),
        ("m1_0_2pose", [(-9, -13), (-9, -12), (-8, -11), (-8, -10)]),
        ("m4_0_2pose", [(-12, -16), (-9, -15), (-8, -14)]),
        ("hammer", [(-3, 1), (-2, 1), (-3, 2), (-2, 3), (-1, 3)]),
    ]
    contours = [
        ("m1_1_0pose", [(-12, -1), (-11, -1), (-10, -1)]),
        ("m3_1_2trail", [(-4, -20), (-7, -15), (-8, -14)]),
        ("m3_1_2lower", [(-8, -13), (-7, -14)]),
        ("m3_1_2rest", [(10, y) for y in range(-12, -8)]),
        ("m1_0_2pose", [(-7, -12), (5, -8)]),
        ("m1_0_2return", [(-8, -10), (-7, -10), (-6, -10), (-5, -10), (6, -8), (8, -11)]),
    ]
    # These locks used to stay brown or become an extension of the
    # farmer's cap. Check both sides and the return stroke as well.
    temples = [
        ("m1_0_2pose", [(3, -10), (5, -10)]),
        ("m1_0_2return", [(4, -10), (6, -10), (7, -11)]),
        ("m4_0_2pose", [(2, -12), (3, -12), (4, -11)]),
        ("m3_0_2pose", [(4, -16), (5, -16), (2, -15)]),
        ("m3_1_2pose", [(4, -11), (5, -11)]),
        ("m4_1_2pose", [(2, -12), (3, -12)]),
    ]
    # The surprised pupils and the trail of the gold hammer used to
    # disappear because those colours also appear in the head.
    cases += [
        ("spin", [(-5, -11), (1, -11)]),
        ("m3_1_2trail", [(8, -27), (9, -27), (11, -27), (12, -27), (13, -27)]),
    ]
    for label, points in cases + contours + temples:
        for mirror in ([False, True] if "_2" in label else [False]):
            tag = label.replace("_2", "_3") if mirror else label
            ram = get(tag)
            frame = (root/(tag+".fb.ppm")).read_bytes().split(b"\n", 3)
            width = int(frame[1].split()[0])
            # Left side of the extended farm, camera inside the wide buffer.
            x, y = position(ram, 0x1fbea)
            y -= stock(ram, 0x13e)
            colors = set()
            indices = (78,) if (label, points) in contours else (72, 73)
            if label == "spin":
                indices = (72,)
            if label.endswith("trail") and (label, points) not in contours:
                indices = (75,)
            for index in indices:
                rgb = stock(ram, 0x10a00 + 2*index)
                channels = [(rgb >> shift) & 31 for shift in (0, 5, 10)]
                colors.add(bytes((v << 3) | (v >> 2) for v in channels))
            for dx, dy in points:
                px = x-1-dx if mirror else x+dx
                offset = 3*((y+dy)*width+px)
                rgb = frame[3][offset:offset+3]
                if (label, points) in temples:
                    assert rgb not in colors and rgb in (MILO_CUT[c] for c in "smyl"), (
                        tag, dx, dy, rgb.hex())
                else:
                    assert rgb in colors, (tag, dx, dy, rgb.hex())


def tool_matrix(run, root):
    # Force all four approaches on a level patch. Let each regular
    # axe hit a different stump six times before it awards the wood.
    s = setup(144,162) + "poke 1fbe2 0000\npoke 11f0c 0000\n"
    def clear():
        return "".join(f"poke {tile(11,y):x} {'02'*11}\n" for y in range(3,11))
    labels = []
    for tool,value,pose,upgraded in [(1,3,0x50,0x48),(3,4,0x58,0x84),(4,9,0x5c,0x80),(16,30,0x68,0x47)]:
        for gold in (False,True):
            big = int(value == 9)
            for face, (x,y) in enumerate(((15,5),(15,7+big),(14,6),(16+big,6))):
                name = f"m{tool}_{int(gold)}_{face}"
                s += clear() + f"poke {tile(15,6):x} {value:02x}\n"
                if value==9:
                    s += f"poke {tile(16,6):x} 0a\npoke {tile(15,7):x} 0b0c\n"
                s += work(x,y,15,6,gold,0 if tool==16 else 3)
                if gold:
                    duration = {1:79, 3:54, 4:54, 16:87}[tool]
                else:
                    duration = (65 if face == 0 else 67) if tool == 16 else 45
                s += f"wait 6\ndump {name}pose\n"
                if name in ("m1_0_2", "m1_0_3"):
                    s += f"wait 22\ndump {name}return\nwait {duration-29}\n"
                elif name == "m1_1_0":
                    s += f"wait 27\ndump spin\nwait {duration-34}\n"
                elif name in ("m3_1_2", "m3_1_3"):
                    s += (f"wait 24\ndump {name}trail\nwait 7\ndump {name}lower\n"
                          f"wait 8\ndump {name}rest\nwait {duration-46}\n")
                elif name == "m3_0_0":
                    s += "wait 20\ndump hammer\nwait 18\n"
                else:
                    s += f"wait {duration-7}\n"
                s += f"dump {name}hit\n"
                s += ("wait 236\n" if tool==4 and not gold else "wait 4\n")+f"dump {name}end\npoke 1fbe6 02000000\n"
                animation = upgraded if gold else pose
                if animation not in (0x47,0x48):
                    animation += face
                labels.append((name,animation,value))
    get = run(s)
    tool_pixels(root, get)
    # Check a visible slice of each drawing. The gold sickle and
    # sprinkler use one spinning pose for every approach.
    patterns = {
        0x47: (-6, -14, "mylly"),        0x48: (-7, -10, "myllyyylllym"),
        0x50: (-7, -10, "myllyyylllym"), 0x51: (-7, -11, "mylllyylllyym"),
        0x52: (-5, -12, "myyllyyyylym"), 0x58: (1, -15, "yylly#"),
        0x59: (-6, -12, "mylllyyl"),     0x5a: (-2, -15, "lyyyylym"),
        0x5c: (-2, -14, "yyymlyym"),     0x5d: (-6, -13, "mylllyyll"),
        0x5e: (-5, -14, "yyyyylyym"),    0x68: (-7, -10, "myllyyylllym"),
        0x69: (-6, -10, "mylllyylllyym"), 0x6a: (-6, -12, "myyllyyyylym"),
        0x80: (-2, -12, "ymsymysm"),     0x81: (-6, -12, "mylllyyllly"),
        0x82: (-2, -14, "llyyllym"),     0x84: (0, -12, "symysm"),
        0x85: (-6, -12, "mylllyyllly"),  0x86: (1, -13, "yllym"),
    }
    for name,pose,value in labels:
        assert get(name+"pose")[0x1fbfa]==pose, (name,get(name+"pose")[0x1fbfa],pose)
        mirror = pose != 0x47 and pose % 4 == 3
        check_cut(root, get, name+"pose", *patterns[pose-int(mirror)], mirror)
        # All four approaches, both levels. Even when a raised blade
        # hides the crown, the exposed locks should belong to Milo.
        ram=get(name+"pose")
        x,y=position(ram,0x1fbea)
        y-=stock(ram,0x13e)
        width,pixels=picture(root,name+"pose")
        locks=sum(pixels[3*(row*width+x-14):3*(row*width+x+14)].count(bytes.fromhex("844218"))
                  for row in range(y-24,y-4))
        # The sprinkler covers the right half of his face.
        assert locks >= (3 if pose == 0x47 else 4), (name, locks)
        assert get(name+"end")[tile(15,6)]==(31 if value==30 else 2), name
        if pose in range(0x5c,0x60):
            assert get(name+"hit")[0x1fbfc]==1, name
        else:
            assert get(name+"hit")[tile(15,6)]==(31 if value==30 else 2), name


def cow_care(run, root):
    # The brush must finish before milking starts. Then pick up one bottle.
    s = setup(88, 136) + "poke 11f1b 0607\npoke 1e800 5904\n"
    s += enter(39, 88, 80)  # Keep the cow and Milo in the visible part of the barn.
    s += f"poke 11f0a 0100\npoke c1c6 0900270000000000{xy(50, 40)}00000000\n"
    s += f"poke 1fbe6 01050002{xy(72, 40)}ffff020000000000060000000001000000\n"
    get = run(s + "wait 12\ndump brush\nwait 70\ndump milk\nwait 62\ndump bottle\n")
    assert get("brush")[0x1fbfa] == 0x67 and get("brush")[0xc1c7] & 3 == 0
    assert get("milk")[0x1fbfa] == 0x7b and get("milk")[0xc1c7] & 3 == 1
    assert get("bottle")[0x1fbf4] == 0x15 and get("bottle")[0xc1c7] & 3 == 3

    check_cut(root, get, "brush", -5, -14, "myyllyyyylym", mirror=True, farm=False)
    check_cut(root, get, "milk", -3, -11, "myyllyyyylym", mirror=True, farm=False)

    # The shine in Milo's fringe stays on his head while milking.
    # Checking just the animation number missed the farmer's cap.
    width, pixels = picture(root, "milk")
    x, y = position(get("milk"), 0x1fbea)
    highlight = bytes.fromhex("ffde7b")
    shine = sum(pixels[3*(row*width+x-9):3*(row*width+x+7)].count(highlight)
                for row in range(y-16, y-7))
    assert shine >= 6, shine


def picture(root, name):
    _, size, _, pixels = (root / (name + ".fb.ppm")).read_bytes().split(b"\n", 3)
    return int(size.split()[0]), pixels


def farm_seasons(run, root, level):
    # Load the real seasonal pictures, moving through both extended strips.
    # Returning to spring also checks that the snowy graphics are not cached.
    x, y = (60 + 5*level)*16 + 8, (58 + 4*level)*16 + 8
    script = setup(88, 136) + "poke 1e800 5904\n"
    seasons = (0, 1, 2, 3, 0)
    for i, season in enumerate(seasons):
        script += f"poke 11f19 {season:02x}\n"
        for part, px, py in (("home", 136, 136), ("barn", 567, 352), ("field", x, y)):
            script += enter(season, px, py) + f"dump {part}{i}\n"
    get = run(script)
    for i, season in enumerate(seasons):
        for part, regions in [
            ("home", [(112, 40, 80, 48)]),
            ("barn", [(8, 50, 50, 34), (132, 50, 88, 34)]),
            ("field", [(265, 155, 95, 45)]),
        ]:
            label = part + str(i)
            ram = get(label)
            assert ram[0x22] == ram[0x11f19] == season
            assert ram[0x1e800] == 0x59 and ram[0x1a3ff] == level
            if part == "field":
                assert position(ram, 0x17d) == (x, y)
            width, pixels = picture(root, label)
            for left, top, w, h in regions:
                snow = 0
                for row in range(top, top+h):
                    off = 3*(row*width+left)
                    for r, g, b in struct.iter_unpack("BBB", pixels[off:off+3*w]):
                        snow += r > 155 and g > 175 and b > 205
                assert (snow > w*h//3) == (season == 3), (level, label, left, snow)


def shed_shadow(run, root):
    scene = setup(336, 446)
    for row in range(23, 32):
        for col in (21, 22, 23, 29, 30, 31):
            scene += f"poke {tile(col, row):x} 02\n"
    for y in (407, 421, 432, 445, 460):
        scene += f"poke d6 {xy(373,y)}\nwait 8\ndump edge{y}\n"
    get = run(scene)
    for y in (432, 445):
        tag = f"edge{y}"
        width, pixels = picture(root, tag)
        cx, cy = position(get(tag), 0x13c)
        # Columns 373..377 are a cast shadow. Roof occlusion starts at 378.
        for x in range(373, 378):
            column = x-cx+(width-256)//2
            points = [3*(row*width+column) for row in range(y-cy-28, y-cy+4)]
            assert any(pixels[i+2] > 137 and pixels[i+2] > pixels[i]+105 for i in points), (tag,x)


def coop_reversal(run, root):
    scene = setup(88, 136) + "poke 1e800 5904\n" + enter(40, 176, 112) + "wait 24\ndump idle\n"
    for i, key in enumerate(("right", "left", "left", "right")):
        scene += f"press b+{key} 10\ndump reversal{i}\n"
    get = run(scene)
    width, pixels = picture(root, "idle")
    # This room fits in 16:9. Its wooden wall must remain still even if
    # the original 256-wide camera is moving inside it.
    wall = slice(width*3*24, width*3*40)
    for i, x in enumerate((196, 176, 156, 176)):
        tag = f"reversal{i}"
        assert position(get(tag), 0xd6) == (x,112), tag
        assert picture(root, tag)[1][wall] == pixels[wall], tag


def inventor_and_delivery(run):
    def morning(day, delivery=False):
        return setup(136, 344, hire=True, construction=True, day=day, hired_on=10, delivery=delivery)
    advance = "press a 4\nwait 16\n"
    get = run(morning(14) + advance*34 + "dump tooearly\n")
    assert get("tooearly")[0x1f804] == 0
    # Pending cow delivery, hammering crew, and the inventor, all on day 15.
    s = morning(15, delivery=True)
    get = run(s + advance*65 + "dump delivery\n")
    b = get("delivery")
    assert b[0x1f804] == 1 and stock(b, 0x1f805) == 15
    assert b[0x22] == 0x5f, "cow naming screen skipped after the visit"


def delayed_inventor(run):
    # Sleep through Spring 15 without leaving the house. A cow delivery
    # on the 16th needs the porch immediately after the inventor leaves.
    s = setup(88, 136, hire=True, day=14, hired_on=10)
    s += "wait 120\n" + "poke 973 02\nwait 444\n"*2
    s += ("dump inside\npoke 11f5a 0280\npoke 98b 00\npoke 17d 88005801\npoke 196 0040\n"
          "until 1f80b == 03 500\ndump greeting\nwait 38\n")
    s += "press a 3\nwait 10\n"*10
    s += "until 1f80c == 08 200\ndump goodbye\nwait 22\n"
    for i in range(9):
        s += f"dump walk{i}\nwait 8\n"
    get = run(s + "press a 4\nwait 16\n"*22 + "dump naming\n")
    assert get("inside")[0x11f1b] == 16 and get("inside")[0x1f804] == 0
    assert position(get("greeting"), 0xd6) == (136, 426)
    bye = get("goodbye")
    assert bye[0x1f80b] == 4 and stock(bye, 0xd4) == 0  # no idle gesture
    assert bye[0x1f804] == 1 and stock(bye, 0x1f805) == 16
    previous = 426
    for i in range(9):
        b = get(f"walk{i}")
        x, y = position(b, 0xd6)
        assert b[0x22] == 0 and not b[0x197] & 0x40, "unexpected farm reload"
        assert x == 136 and 0 < previous-y <= 8, (i, previous, x, y)
        previous = y
    assert get("naming")[0x22] == 0x5f


def missed_morning(run):
    # Skip the porch on the day of each visit. Even a save/reload and
    # a night away must leave town alone and preserve the invitation.
    for day, hired_on in ((10, None), (15, 10)):
        s = setup(88, 136, hire=True, day=day-1, hired_on=hired_on)
        s += ("wait 110\npoke 973 02\nwait 440\ndump awake\n"
              "save 6\nwait 10\nload 6\nwait 10\ndump loaded\n")
        s += enter(4, 136, 120) + "dump town\npoke 973 02\nwait 440\ndump next\n"
        s += enter(0, 136, 344)
        if hired_on:
            advance = "press a 4\nwait 16\n"
            s += advance*48 + "dump arrival\n"
            s += enter(21, 136, 120) + enter(0, 136, 344) + advance*32 + "dump back\n"
        else:
            s += "wait 40\ndump arrival\n"
        get = run(s)
        for tag in ("awake", "loaded", "town", "next"):
            b = get(tag)
            assert b[0x11f1b] == day + (tag == "next"), (day, tag)
            if hired_on:
                # Already hired, he can sleep or eat breakfast off screen.
                assert b[0x1fbe6] == 1 and b[0x1fbe7] in (0, 9, 11), tag
            else:
                assert b[0x1fbe6:0x1fbe8] == bytes((3, 0)), tag
            assert b[0x22] >= 4 and b[0x1f80b] == b[0x1f804] == 0
            assert stock(b, 0x1f805) == (hired_on + 1 if hired_on else 0)
        if hired_on:
            for tag in ("arrival", "back"):
                b = get(tag)
                assert b[0x1f804] == 1 and stock(b, 0x1f805) == day + 1
                assert b[0x1f80b] == 0
            assert position(get("back"), 0xd6) == (136, 344), "visit repeated"
        else:
            assert get("arrival")[0x1fbe7] in (7, 10)


def enter(number, x, y):
    return f"poke 98b {number:02x}\npoke 17d {xy(x,y)}\npoke 196 0040\nwait 220\n"


def paint_shelf(run, root):
    # Five cans. Each keeps its own place, including after a quick load
    # or a different tool exchange with an empty or occupied second slot.
    start = (setup(88, 136) + "poke 11f00 ffff0000\npoke 1f800 010203040300000006\n"
             "poke 1a3e0 01\npoke 1a3f6 1f0000\npoke 921 00000000\n" + enter(38, 152, 182))
    def samples(tag, columns, y):
        width, rgb = picture(root, tag)
        return [rgb[i:i+3] for col in columns for i in [3*(y*width+(width-256)//2+col)]]
    def colors(tag):
        return samples(tag, range(152, 217, 16), 201)
    for pack in (0, 3):
        scene = start + f"poke 923 {pack:02x}\npress down 2\nwait 3\ndump rack\n"
        for i in range(5):
            scene += (f"poke d6 {xy(152+i*16,182)}\npress down 2\nwait 3\npress a 1\nwait 46\n"
                      f"dump color{i}\npress a 2\nwait 4\ndump again{i}\nwait 40\n")
        scene += ("press x 2\nwait 60\ndump inpack\npress x 2\nwait 60\n"
                  "save 7\nwait 4\nload 7\nwait 5\ndump restored\n"
                  f"poke d6 {xy(200,163)}\npress up 2\nwait 3\npress a 1\nwait 55\ndump axe\n"
                  f"poke d6 {xy(128,133)}\nwait 5\ndump counter\n")
        get = run(scene + enter(38, 128, 133) + "dump reentered\n")
        original = colors("rack")
        assert len(set(original)) == 5
        for i in range(5):
            label = f"color{i}"
            assert get(label)[0x921:0x925] == bytes((13, 0, pack, 0))
            assert get(label)[0x1a3e0] == i+1
            assert stock(get(f"again{i}"), 0xd4) != 4
            assert [j for j, color in enumerate(colors(label)) if color != original[j]] == [i]
        assert colors("inpack") == colors("restored") == colors("color4")
        assert get("axe")[0x921:0x925] == bytes((4, 0, pack, 0))
        assert colors("axe") == original
        # The end caps of the shorter vanilla counter must not run through
        # the middle of the plank, even after removing the axe.
        for tag in ("rack", "counter"):
            for y in range(147, 158):
                left, right = samples(tag, [48, 207], y)
                assert left not in (b"\x4a\x08\x00", b"\x31\x08\x00")
                assert right not in (b"\x4a\x08\x00", b"\x31\x08\x00")
        # The former right end of the bench now has the same surface
        # as the same empty slot after leaving and re-entering.
        for y in range(144, 159):
            assert samples("counter", range(200, 208), y) == samples("reentered", range(200, 208), y)


def tool_levels(run, root):
    config = root/"config.ini"
    original = config.read_text()
    for level, option in ((1, "[Cheats]\nToolLevel = 1"), (2, "[Cheats]\nToolLevel = 2"),
                          (2, "[Improvements]\nGoldTools = 1")):
        config.write_text(original + "\n" + option + "\n")
        s = setup(144, 162) + "poke 11f00 ffff1f00\npoke 921 11000300\npoke 1e92e 80\nwait 15\ndump mixed\n"
        for row in range(3, 11):
            s += f"poke {tile(11,row):x} {'02'*11}\n"
        s += f"poke {tile(15,6):x} 03\n" + work(14, 6, 15, 6, level == 1, 3)
        get = run(s + "wait 8\ndump swing\nwait 86\ndump cut\n")
        b = get("mixed")
        assert b[0x921:0x925] == (bytes([1,0,3,0]) if level == 1 else bytes([17,0,19,0]))
        assert b[0x11f00:0x11f03] == bytes.fromhex("faff00" if level == 1 else "f07f1a")
        assert get("swing")[0x1e92e] == (0x80 if level == 1 else 0x9f)
        assert get("swing")[0x1fbfa] == (0x52 if level == 1 else 0x48)
        assert get("cut")[tile(15, 6)] == 2
    config.write_text(original)


def sack_and_route(run):
    # Both routes must go around the end of the counter, via the centre aisle.
    shed = setup(88, 136) + "poke 1f804 0300000000\npoke 921 03000100\n" + enter(38, 56, 168)
    for button in ("tap", "left"):
        get = run(shed + f"mouse 128 88 {button}\nwait 1\nmouse 128 88 up\n"
                  "wait 91\ndump aisle\nwait 160\ndump arrived\n")
        x, y = position(get("aisle"), 0xd6)
        assert 118 <= x <= 138 and 112 < y < 160, (button, x, y)
        x, y = position(get("arrived"), 0xd6)
        assert abs(x-56) <= 2 and abs(y-88) <= 2, (button, x, y)

    # The bright part of an exit is walkable even though its tile ID
    # (FF) would mean an invalid cell on the outdoor expansion.
    get = run(shed + "mouse 198 204 tap\nwait 300\ndump exited\n")
    assert get("exited")[0x22] < 4

    get = run(shed + "press up 2\nwait 2\ndump tools\npress a 2\nwait 10\ndump reach\n"
              "wait 60\ndump worn\npress x 2\nwait 70\ndump packed\nwait 40\n"
              "press x 2\nwait 10\ndump showing\nwait 65\ndump unbagged\n" + enter(40, 40, 104) +
              "poke 11f10 1400\ndump inside\npress left 4\npress y 1\nwait 90\ndump full\n")
    assert stock(get("reach"), 0xd4) == 4 and stock(get("reach"), 0x901) == 0x11
    assert get("tools")[0x921:0x925] == get("reach")[0x921:0x925]
    assert get("packed")[0x921:0x925] == bytes([1, 0, 27, 0])
    assert stock(get("showing"), 0xd4) == 0x1c and stock(get("showing"), 0x901) == 0x90
    for frame in ("worn", "unbagged", "inside", "full"):
        assert get(frame)[0x921:0x925] == bytes([27, 0, 1, 0]), frame
        assert get(frame)[0x1f81e] == 0
    assert get("full")[0x1f808] == 12 and stock(get("full"), 0x11f10) == 8

    # Real shelf exchange. With both slots taken, the milker replaces
    # the bag in hand, which must be retrievable again with all its hay.
    get = run(shed + "poke 11f01 20\npoke 1f808 06\n" + enter(38, 56, 168) +
              "press up 2\nwait 2\npress a 2\nwait 45\npress right 16\npress up 2\nwait 4\n"
              "press a 2\nwait 55\ndump milker\npress left 16\npress up 2\nwait 3\n"
              "press a 2\nwait 45\ndump recovered\n")
    assert get("milker")[0x921:0x925] == bytes([14, 0, 1, 0])
    assert get("recovered")[0x921:0x925] == bytes([27, 0, 1, 0])
    assert get("recovered")[0x1f808] == 6

    # Empty pack: stash the equipped tool. A second reach returns the
    # bag to its hook, preserving its contents and the stashed tool.
    get = run(shed + "poke 921 03000000\npoke 1f808 07\npress up 2\nwait 2\n"
              "press a 1\nwait 50\ndump first\npress a 1\nwait 50\ndump returned\n")
    assert get("first")[0x921:0x925] == bytes([27, 0, 3, 0])
    assert get("returned")[0x921:0x925] == bytes([0, 0, 3, 0])
    assert get("returned")[0x1f808] == 7

    get = run(shed + "poke d6 " + xy(64,132) + "\npress left 72\ndump wallL\npress right 235\ndump wallR\n")
    assert position(get("wallL"),0xd6)[0] == 40 and position(get("wallR"),0xd6)[0] == 215
    for row in (10,11,15,16,17,21,22,23):
        a = 0x2000+row*64
        assert get("wallR")[a+48:a+52] == get("wallR")[a+28:a+32]

    for stage in (1,2,3):
        guide = shed + f"poke 1f804 {stage:02x}\npoke d6 " + xy(168,88) + "\n"
        get = run(guide + "press up 3\nwait 3\npress a 2\nwait 82\npress right 2\n"
                  "wait 4\npress down 2\nwait 3\ndump guide\npress a 2\nwait 40\ndump done\n")
        assert get("guide")[0x19a] == 3 and get("guide")[0x18a] == (11 if stage == 1 else 12)
        assert get("done")[0x19a] == 1

    # The final confirm is still held when the host dialogue releases
    # control. It must not trigger the guide again.
    get = run(guide + "press up 3\nwait 3\npress a 2\nwait 82\npress right 2\n"
              "wait 4\npress down 2\nwait 12\npress a 2\nwait 100\npress a 4\n"
              "wait 100\npress a 8\nwait 40\ndump closed\n")
    assert get("closed")[0x19a] == 1 and get("closed")[0x18a] == 12

    feed = setup(88, 136) + "poke 921 00000000\npoke 1f804 0300000101\npoke 92c 000000000000\n" + enter(40, 72, 56)
    get = run(feed + "press up 4\npress a 1\nwait 90\ndump empty\n")
    assert get("empty")[0x1f808] == 0 and get("empty")[0x931] == 1


def hay_refills(run):
    # Regular and expanded chutes, including the second barn dispenser.
    # Approach the lip, the front sign and both edges of the two feed tiles.
    cases = [(39, False, 216, 168, "right", "a"), (39, False, 232, 216, "up", "y"),
             (39, True, 40, 156, "left", "a"), (39, True, 440, 184, "right", "y"),
             (39, True, 40, 192, "left", "y"), (40, False, 40, 104, "left", "y"),
             (40, True, 40, 94, "left", "a"), (40, True, 24, 152, "up", "y"),
             (40, True, 54, 104, "left", "y")]
    for room, wide, x, y, face, key in cases:
        scene = (setup(88, 136) + f"poke 1e800 {'5904' if wide else '0000'}\n"
                 "poke 1f804 0300000000\npoke 921 1b000300\npoke 11f10 e703\n"
                 + enter(room, x, y) + f"press {face} 4\nwait 2\n")
        get = run(scene + f"press {key} 1\nwait 50\ndump filled\n")
        ram = get("filled")
        assert (ram[0x1f808], stock(ram, 0x11f10)) == (12, 987), (room, wide, x, y)
    # Finite supply, empty silo and repeated use with an already full bag.
    for hay, stockpile, expected, left in [(4, 3, 7, 0), (4, 0, 4, 0), (12, 999, 12, 999)]:
        get = run(scene + f"poke 1f808 {hay:02x}\npoke 11f10 {struct.pack('<H', stockpile).hex()}\n"
                  "press y 1\nwait 60\ndump partial\n")
        ram = get("partial")
        assert (ram[0x1f808], stock(ram, 0x11f10)) == (expected, left)


def changed_columns(root, tag):
    width, before = picture(root, "before")
    _, after = picture(root, tag)
    return {(i // 3) % width for i, (a, b) in enumerate(zip(before, after)) if a != b}


def hay_throws(run, root):
    # Original and expanded interiors, both faces of the partition.
    # At a hidden position even the whole-frame image must be unchanged
    # before the hay leaves the bag. Test without the helper overlay too.
    cases = [(False, 70, 216, "right", 8), (False, 154, 216, "left", 2),
             (True, 102, 216, "right", 6), (True, 186, 216, "left", 1),
             (True, 278, 88, "right", 19), (True, 392, 88, "left", 14)]
    for i, (wide, x, y, direction, target) in enumerate(cases):
        script = (setup(88, 136) + f"poke 1e800 {'5904' if wide else '0000'}\n"
                  "poke 1f804 030000000c\npoke 921 1b000300\npoke 930 000000000000\n"
                  "poke 1e8c6 00000000\n" + enter(39, x, y) + f"press {direction} 2\nwait 4\n")
        get = run(script + "dump before\npress y 1\nwait 5\ndump raised\nwait 8\ndump flight\n"
                  "wait 19\ndump landed\npress y 1\nwait 45\ndump repeated\n")
        assert get("raised")[0x1f81e] == 3 and get("flight")[0x1f808] == 12
        assert get("flight")[0x930] == 0
        for tag in ("landed", "repeated"):
            ram = get(tag)
            bits = stock(ram, 0x932) | (stock(ram, 0x1e8c6) << 16)
            assert (ram[0x930], bits, ram[0x1f808]) == (1, 1 << target, 11), (i, tag)
            assert ram[0x921:0x925] == bytes((27, 0, 3, 0))
        before = (root/"before.fb.ppm").read_bytes()
        raised = (root/"raised.fb.ppm").read_bytes()
        assert (before == raised) == (i < 4), i
        if i < 4:
            # The farmer is behind a beam. During the throw only the
            # open column above the final portion should change.
            box = changed_columns(root, "landed")
            assert box and changed_columns(root, "flight") <= box, i
    # If another actor gets there first, leave the portion in the bag.
    get = run(script + "press a 1\nwait 5\npoke 930 01000040\nwait 40\ndump taken\n")
    assert get("taken")[0x930] == 1 and get("taken")[0x1f808] == 12
    # Restore a quick state during the throw and deposit exactly once.
    get = run(script + "press a 1\nwait 5\nsave 6\nwait 46\nload 6\nwait 44\ndump resumed\n")
    assert get("resumed")[0x930] == 1 and get("resumed")[0x1f808] == 11

    # Face a chicken feeder head-on, then from either edge of the slot.
    # Keep the hay in the lane between the raised bag and that feeder.
    for wide, x, y in ((False, 72, 56), (True, 120, 72), (True, 112, 72), (True, 127, 72)):
        scene = (setup(88, 136) + f"poke 1e800 {'5904' if wide else '0000'}\n"
                 "poke 1f804 030000000c\npoke 921 1b000300\npoke 930 000000000000\n"
                 "poke 1e8c6 00000000\n" + enter(40, x, y) + "press up 2\nwait 4\n")
        get = run(scene + "dump before\npress y 1\nwait 5\ndump raised\nwait 6\ndump peak\n"
                  "wait 3\ndump falling\nwait 22\ndump landed\n")
        assert get("landed")[0x1f808] == 11 and get("landed")[0x931] == 1
        lane = changed_columns(root, "raised") | changed_columns(root, "landed")
        for tag in ("peak", "falling"):
            cols = changed_columns(root, tag)
            assert min(cols) >= min(lane)-1 and max(cols) <= max(lane)+1, (wide, x, tag)

    # A keeps interacting normally away from a trough. A deliberate
    # tool throw on the floor spends exactly one portion on landing.
    for room in (39, 40):
        for wide in (False, True):
            scene = (setup(88, 136) + f"poke 1e800 {'5904' if wide else '0000'}\n"
                     "poke 1f804 0300000003\npoke 921 1b000300\npoke 930 000000000000\n"
                     "poke 1e8c6 00000000\n" + enter(room, 56, 136) + "press down 2\nwait 5\n")
            get = run(scene + "press a 1\nwait 24\ndump idle\npress y 1\nwait 10\ndump mid\n"
                      "save 6\nwait 36\ndump fell\nload 6\nwait 40\ndump reloaded\n"
                      "press y 40\ndump held\n")
            for tag, remaining in (("idle", 3), ("mid", 3), ("fell", 2), ("reloaded", 2), ("held", 1)):
                b = get(tag)
                assert b[0x1f808] == remaining, (room, wide, tag, b[0x1f808])
                assert b[0x930:0x936] == bytes(6) and b[0x1e8c6:0x1e8ca] == bytes(4)
                assert b[0x921:0x925] == bytes((27, 0, 3, 0))
            assert get("mid")[0x1f81f] & 31 == 31


def bedtime(run, root):
    home = (setup(88, 136) + "poke 11f1c 1200\npoke 1fbe5 01010900\npoke 1f804 02\n")
    pages = set()
    for x, y, direction, done, index in [
            (76, 120, "left", 1, 0), (42, 86, "down", 0, 0), (50, 170, "up", 1, 1),
            (76, 130, "left", 1, 2), (76, 130, "left", 1, 3), (75, 131, "right", 1, 0)]:
        scene = home + enter(43, x, y) + "poke 1fbe7 0900\n"
        scene += f"poke 1e931 {done:02x}01{index:02x}\npress {direction} 5\nwait 3\n"
        get = run(scene + "press a 2\nwait 54\ndump night\npress a 5\nwait 30\ndump closed\n")
        assert get("closed")[0x1fbe7] == 9
        if direction == "right":
            assert get("night")[0x1e933] == index
        else:
            assert get("closed")[0x1e933] == (index+1) % 4
            pages.add((root/"night.fb.ppm").read_bytes().split(b"\n", 3)[3][-398*68*3:])
    assert len(pages) == 5


def milo_feeding(run):
    for stage in (2, 3):
        # Left hand stall 6. Test both a single bundle and the gifted bag.
        scene = (setup(88, 136) + f"poke 1e800 5904\npoke 1f804 {stage:02x}\npoke 930 000000000000\n"
                 + enter(39, 150, 216) + "poke 11f0a 0100\n"
                 f"poke c226 0903270000000000{xy(46, 55)}00000000\n"
                 f"poke 1fbe6 01050002{xy(88,216)}06000e0200000000050000000000000100\n")
        get = run(scene + "wait 6\ndump toss\nwait 18\ndump done\n")
        assert get("toss")[0x1fbfa] == 0x1e and get("toss")[0x930] == 0
        assert stock(get("done"), 0x932) == 64 and get("done")[0x1fbfd] == 0


def remote_actions(run, root):
    def move(x, y, direction):
        return f"poke d6 {xy(x,y)}\npress {direction} 3\nwait 4\n"

    def pixels(tag):
        return (root/(tag + ".fb.ppm")).read_bytes().split(b"\n", 3)[3]

    def prompt(tag):
        # Green OK disc in the real rendered frame. A modal picker replaces it.
        return pixels(tag).count(bytes.fromhex("3e9a3c")) >= 180

    cottage = (setup(88, 136) + "remote on\npoke 11f1c 0a00\npoke 1fbe5 01010000\n"
               "poke 1f804 03\npoke 921 00000000\n" + enter(43, 128, 184))
    bench = move(104, 88, "up")
    run(cottage + "dump entrance\n" + move(120, 153, "up") + "dump table\n"
        "poke 98a 01\ndump locked\npoke 98a 00\n" + move(120, 151, "down") + "dump away\n"
        + move(166, 136, "right") + "dump greet\n" + bench +
        "dump bench\nremote ok\nwait 105\ndump explanation\n")
    for name in ("entrance", "locked", "away"):
        assert not prompt(name), name
    for name in ("table", "greet", "bench", "explanation"):
        assert prompt(name), name
    # The desk, Milo and his rack have different captions and artwork.
    assert len({pixels(k)[184*398*3:214*398*3] for k in ("table","greet","bench")}) == 3
    assert bytes.fromhex("3e9a3c") in pixels("explanation")[:40*398*3]

    # The bell gives the player a second action at the rack. Back must
    # neither open the tool message nor start using the bell.
    get = run(cottage + bench + "poke 921 0b000300\nwait 3\ndump pair\nremote ok\nwait 6\ndump choices\n"
              "remote back\nwait 8\ndump cancelled\nremote ok\nwait 8\npress down 2\nwait 3\n"
              "remote ok\nwait 4\ndump ring\nwait 130\nremote hold\nwait 8\ndump shortcuts\n"
              "remote back\nwait 5\ndump resumed\n")
    assert prompt("pair") and not prompt("choices")
    assert prompt("cancelled") and get("cancelled")[0xd4] == 0
    assert get("ring")[0xd4] == 0x0a
    assert not prompt("shortcuts") and prompt("resumed")

    shed = setup(88, 136) + "remote on\npoke 1f804 0300000000\npoke 921 03000100\n" + enter(38, 56, 168)
    get = run(shed + move(168, 88, "up") + "remote ok\nwait 82\ndump list\nremote back\nwait 40\ndump closed\n")
    assert get("list")[0x19a] == 3 and get("closed")[0x19a] == 1
    get = run(shed + "press up 2\nwait 2\nremote ok\nwait 58\ndump got\n" + enter(40, 40, 104) +
              "poke 11f10 1400\npress left 4\nwait 5\ndump fill\nremote ok\nwait 88\ndump full\n"
              "remote ok\nwait 20\ndump atlimit\n")
    assert get("got")[0x921] == 27
    assert prompt("fill") and prompt("full") and not prompt("atlimit")
    assert get("atlimit")[0x11f10] == 8 and get("atlimit")[0x1f808] == 12

    # Check the original barn and the very last extra cow. Load the records
    # before entering so the game, not the test, creates the moving actors.
    for expanded in (False, True):
        slot = 0x1e940 + 7*64 if expanded else 0xb586 + 24*64
        cow = 0x1e804 + 7*16 if expanded else 0xc1c6
        s = setup(88, 136) + "remote on\n" + ("poke 1e800 5904\n" if expanded else "")
        s += f"poke 11f0a 0100\npoke {cow:x} 0900270000000000{xy(64,48)}00000000\n"
        s += enter(39, 88, 48) + "press left 2\nwait 4\n"
        for tool, status, daily, name in ((14, 9, 0, "milk"), (14, 9, 2, "milked"),
                                           (15, 9, 0, "brush"), (15, 9, 1, "brushed"),
                                           (9, 9, 0, "healthy"), (9, 41, 0, "sick")):
            s += f"poke {slot+26:x} {xy(67,48)}\npoke {cow:x} {status:02x}{daily:02x}27\n"
            s += f"poke 921 {tool:02x}00\ndump {name}\n"
        run(s)
        # The OK disc moves up by half a row when a second action joins Talk.
        for name in ("milk", "milked", "brush", "brushed", "healthy", "sick"):
            assert prompt(name), (expanded, name)
            two = bytes.fromhex("3e9a3c") in pixels(name)[178*398*3:188*398*3]
            assert two == (name in ("milk", "brush", "sick")), (expanded, name)


def courtship(run):
    home = setup(88, 136) + "poke 11f1c 0a00\npoke 1fbe5 01010000\npoke 1f804 02\n" + enter(43, 184, 154)
    chat = "press a 3\nwait 70\npress down 3\nwait 4\npress a 5\nwait 50\n"
    get = run(home + "suitor 5 96\n" + chat + "press a 4\nwait 30\nsave 7\nwait 4\nsuitor 5 12\nwait 4\n"
              "load 7\nwait 4\nsave 8\nwait 4\ndump restored\n")
    assert stock(get("restored"), 0x1f820) == (100 | 0x400)
    # Start the pickup animation so the engine actually allocates the milk
    # sprite. A synthetic map record can point at an unrelated object.
    get = run(home + "suitor 5 112\npress up 3\npoke 91d 17\npoke d2 01400400\nwait 50\ndump milk\n"
              "press a 3\nwait 60\npress a 4\nwait 40\nsave 7\nwait 3\ndump present\n")
    assert get("milk")[0x91d] == 0x17 and stock(get("milk"), 0xd2) & 2
    assert stock(get("present"), 0x1f820) & 0x3ff == 232
    assert get("present")[0x91d] == 0

    for festival, x, y in ((8, 312, 344), (9, 296, 328)):
        scene = setup(136, 408) + "poke 1fbe6 0100\nsuitor 5 440\npoke 11f74 0000000000000000\n"
        scene += enter(festival, 312, 344) + "poke 11f7b 00\nwait 30\npoke d2 0140\n"
        scene += f"poke d6 {xy(x,y)}\npoke da 0100\npress up 2\nwait 3\npress a 3\nwait 40\n"
        get = run(scene + "save 7\nwait 3\ndump festival\n")
        assert stock(get("festival"), 0x1f820) & 0x3ff == 444, festival


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("state", type=Path)
    parser.add_argument("--exe", type=Path, default=Path("HarvestMoonNative.exe"))
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        exe = Path(shutil.copy(args.exe, root))
        for lib in args.exe.parent.glob("SDL3*.dll"):
            shutil.copy(lib, root)
        # The two farm sizes below must come from the test config. A modern
        # quick state otherwise restores the player's own settings on load.
        # Clear only the optional profile in the disposable copy.
        state = bytearray(args.state.read_bytes())
        if state.startswith(b"HMNATST1") and len(state) >= 32:
            end = 32 + struct.unpack_from("<I", state, 12)[0]
            if 160 <= end <= len(state) and state[end-128:end-124] == b"HM\x01\x02":
                state[end-128:end] = bytes(128)
        (root/(args.game.stem + ".st1")).write_bytes(state)
        (root/"config.ini").write_text("[General]\nLanguage = pt-BR\n[Video]\nWidescreen = 1\n"
                                      "[Improvements]\nDayLength = 2\nFarmHelper = 1\n"
                                      "FarmExpansion = 1\nLivestockExpansion = 1\n")

        def run(script):
            (root/"checks.txt").write_text(script + "quit\n")
            subprocess.run([exe, "--game", args.game.resolve(), "--headless", "--mods",
                            "--script-menus", "--script", "checks.txt", "--saves", ".",
                            "--dump-dir", "."], cwd=root, check=True, timeout=60)
            return lambda tag: (root/(tag + ".wram")).read_bytes()

        for level in (2, 1):
            with (root/"config.ini").open("a") as config:
                config.write(f"FarmExpansion = {level}\n")
            farm_seasons(run, root, level)
        roof(run)
        tools(run)
        tool_matrix(run, root)
        cow_care(run, root)
        visit(run, (64, 424), (136, 392))
        visit(run, (136, 392), (64, 424), age=4)
        visit(run, (72, 200), (120, 392), construction=True)
        visit(run, (104, 424), (136, 424), decline=True)
        with (root/"config.ini").open("a") as config:
            config.write("\nMaleSuitors = 1\nExpandedShed = 1\nMouseControls = 1\nFastText = 1\n"
                         "[Touch]\nContextButtons = 1\nTouchWalk = 1\n")
        paint_shelf(run, root)
        tool_levels(run, root)
        shed_shadow(run, root)
        coop_reversal(run, root)
        inventor_and_delivery(run)
        delayed_inventor(run)
        missed_morning(run)
        sack_and_route(run)
        remote_actions(run, root)
        courtship(run)
        bedtime(run, root)
        milo_feeding(run)
        with (root/"config.ini").open("a") as config:
            config.write("\n[Improvements]\nFarmHelper = 0\n")
        hay_refills(run)
        hay_throws(run, root)
        print("Milo checks passed")


if __name__ == "__main__":
    main()
