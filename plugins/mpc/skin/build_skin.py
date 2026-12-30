#!/usr/bin/env python3
"""build_skin.py - builds Chop Lab's MPC touch pages into ../skins/.

  F1 FLIP      the loop as coloured chops, the 16 steps they are rearranged into (tap to change), flip styles
  F2 CHOP      how the loop is cut, moving a chop's start, tempo, pitch, and the 16 pads
  F3 RECIPES   21 packs, and what each recipe does to the 16 steps
  F4 FIND      the samples: any folder on any drive, WAV or MP3
  F5 SOUND     filter, drive, envelope, lo-fi, notes

The pictures are drawn by art/pages.js (node skin/art/render.js) into images/, with their places in layout.json.
The parameters come from the plugin:  host_sim <native build> dump > params.json

    python3 skin/build_skin.py params.json
"""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PLUGIN = os.path.dirname(HERE)
INK, SOFT, CYAN = "ffe9e9ee", "ff9aa0ad", "ff4fd6ff"

# ---------------------------------------------------------------- order-preserving JSON
# The MPC's skin parser reads keys in order and relies on duplicate "version" keys, so the
# files are handled as lists of (key, value) pairs, never as dicts.

class Obj(list):
    pass


def load_pairs(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f, object_pairs_hook=lambda pairs: Obj(pairs))


def dump_pairs(value, indent=0):
    pad = "  " * indent
    if isinstance(value, Obj):
        if not value:
            return "{}"
        items = ["%s  %s: %s" % (pad, json.dumps(k), dump_pairs(v, indent + 1)) for k, v in value]
        return "{\n" + ",\n".join(items) + "\n" + pad + "}"
    if isinstance(value, list):
        if not value:
            return "[]"
        items = ["%s  %s" % (pad, dump_pairs(v, indent + 1)) for v in value]
        return "[\n" + ",\n".join(items) + "\n" + pad + "]"
    return json.dumps(value)


def get(obj, key):
    for k, v in obj:
        if k == key:
            return v
    raise KeyError(key)


def setk(obj, key, value):
    for i, (k, v) in enumerate(obj):
        if k == key:
            obj[i] = (k, value)
            return
    obj.append((key, value))


def O(*pairs):
    return Obj(list(pairs))

# ---------------------------------------------------------------- component helpers

def bounds(x, y, w, h, focus="No", when=None, hide=False):
    pairs = [("version", 2 if when else 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", "Hide" if hide else "Show"),
             ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "%d %d %d %d" % (x, y, w, h))]
    if when:
        pairs.append(("additionalInvalidatingHandles", list(when)))
    return Obj(pairs)


def entry(name, kind, data, b, handle=None):
    remap = [O(("key", "Data"), ("value", handle))] if handle else []
    return O(("version", 2), ("componentData", O(("version", 1), ("name", name), ("type", kind), ("data", data))),
             ("handle remapping", O(("version", 1), ("map", remap))), ("bounds", b))


def text_style(height, colour, just, style="Bold"):
    return O(("version", 1), ("font", O(("version", 1), ("name", "Titillium Web"), ("style", style), ("height", float(height)))),
             ("colour", colour), ("justification", just), ("case", "Original"))


def background(colour="0"):
    side = lambda: O(("version", 1), ("colour", colour), ("image", ""))
    return O(("version", 1), ("focussed", side()), ("unfocussed", side()))


def component(children, actions=(), colour="0", ignore=False):
    return O(("version", 2), ("actions", list(actions)), ("backgroundData", background(colour)), ("ignoreMousePresses", ignore),
             ("disableCoarseDataWheel", False), ("componentsData", children))


def action(on, handler, extra=""):
    return O(("version", 1), ("onAction", on), ("handler", handler), ("handleName", "Data"), ("additionalData", extra))


def overlay(kind, *extra):
    lost = O(("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"), ("handleName", "Focus Lost"), ("additionalData", ""))
    first = 2 if kind == "KnobOverlay" else 1
    data = O(("version", first), ("version", 1), ("actions", [lost]), *extra, ("handleName", "Data"))
    return component([entry("overlay", kind, data, bounds(0, 0, 1280, 800))], colour="ff17181d", ignore=True)


def touch(overlay_name):
    """Touching a control brings its Q-Links up; a double tap opens the big editor or the list."""
    return [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", overlay_name), action("Enter Pressed", "Show Overlay", overlay_name)]


def focus_ring(w, h):
    e = entry("focus", "Focus", O(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", "ffe9e9ee"), ("backgroundInset", 4.0),
                                  ("outlineThickness", 2.0)), bounds(0, 0, w, h))
    setk(get(e, "bounds"), "whenVisible", "WhenFocussed")
    return e


def fader(pic, drag):
    w, h = pic["w"], pic["h"]
    knob = O(("version", 3), ("knobType", "FilmStrip"), ("filmStrip", pic["name"] + ".png"), ("numFrames", pic["frames"]), ("invert", False),
             ("dragOrientation", drag), ("handleName", "Data"))
    return component([focus_ring(w, h), entry("fader", "Knob", knob, bounds(0, 0, w, h))], touch("knob overlay"))


class Pages:
    def __init__(self, params, layout):
        self.index = {p["name"]: p["index"] for p in params}
        self.pics = {p["name"]: p for p in layout}
        self.defs = [("knob overlay", overlay("KnobOverlay", ("overlayType", "Knob With Header"), ("scaleType", "Linear"),
                                              ("polarityType", "Unipolar"), ("showMinusSign", True))),
                     ("menu overlay", overlay("MenuOverlay", ("withNumbers", False)))]
        self.items = []

    def p(self, name):
        return "Parameter %d" % self.index[name]

    def when(self, step, count, name):
        return "IndexedEnabling/%d/%d/%s" % (step, count, self.p(name))

    def picture(self, name, when=None, x=None, y=None):
        q = dict(self.pics[name])
        q["x"], q["y"] = q["x"] if x is None else x, q["y"] if y is None else y
        self.items.append(entry(name, "Image", O(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", name + ".png")),
                                bounds(q["x"], q["y"], q["w"], q["h"], when=when)))

    def follow(self, name, param, x=None, y=None):
        """A picture strip that shows the frame of a parameter's step; one strip can be used in many places."""
        q = dict(self.pics[name])
        q["x"], q["y"] = q["x"] if x is None else x, q["y"] if y is None else y
        self.items.append(entry(name, "Image", O(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", name + ".png"),
                                                 ("numFrames", q["frames"]), ("handleName", self.p(param))), bounds(q["x"], q["y"], q["w"], q["h"])))

    def pick(self, name, param, step, count, when=None):
        """One choice of several."""
        q = self.pics[name + "_off"]
        self.items.append(entry(name, "Button", O(("version", 2), ("onImage", name + "_on.png"), ("offImage", name + "_off.png"), ("buttonId", step),
                                                  ("numButtonsInGroup", count), ("handleName", self.p(param)), ("gestureBehaviour", "Instant")),
                                bounds(q["x"], q["y"], q["w"], q["h"], when=when)))

    def switch(self, name, param):
        """On or off, flipped by a tap."""
        self.pick(name, param, 1, 1)

    def press(self, name, param, number=1, count=2, x=None, y=None):
        """A button that acts once per tap: it sets `param` to `number` of 0..count-1 while the finger is down."""
        q = self.pics[name + "_off"]
        x, y = q["x"] if x is None else x, q["y"] if y is None else y
        self.items.append(entry(name, "Button", O(("version", 2), ("onImage", name + "_on.png"), ("offImage", name + "_off.png"), ("buttonId", number),
                                                  ("numButtonsInGroup", count), ("handleName", "ResetOnGestureEnd/" + self.p(param)), ("gestureBehaviour", "Hold")),
                                bounds(x, y, q["w"], q["h"])))

    def slide(self, name, param, drag):
        q = self.pics[name]
        self.defs.append((name, fader(q, drag)))
        self.items.append(entry(name, name, O(("version", 1), ("handleName", "Data")), bounds(q["x"], q["y"], q["w"], q["h"], "Yes"), self.p(param)))

    def value(self, param, x, y, w, h, height, colour, just="horizontallyCentred verticallyCentred", style="Bold", when=None):
        self.items.append(entry(param, "Label", O(("version", 1), ("textStyle", text_style(height, colour, just, style)), ("type", "Value"),
                                                  ("handleName", self.p(param))), bounds(x, y, w, h, when=when, hide=True)))

    def tab(self, number, name):
        root = component(self.items, colour="ff0e0f12")
        self.items = []
        return O(("version", 1), ("tabName", name), ("fnKeyIndex", number), ("fnKeySubIndex", 0), ("componentDefinition", root), ("qlinkBoundsData", []))


LEFT, RIGHT, MID = "left verticallyCentred", "right verticallyCentred", "horizontallyCentred verticallyCentred"
FLIP_X = [34 + i * 136 for i in range(7)]
DO = {n: i + 1 for i, n in enumerate(["new", "back", "clear", "surprise", "any", "off", "rows_up", "rows_down", "files_up", "files_down", "refresh", "half", "double"])}
DO.update(folder_up=22, drives=23, part_back=24, part_next=25, save_chops=26)
DOS, NUDGE = 27, 14                                      # chop::kNumDos, chop::doNudge
CHOP_SLIDERS = ["Pitch", "Sensitivity", "Volume", "Key Lock", "BPM", "Swing"]
SOUND_SLIDERS = ["Cutoff", "Resonance", "Drive", "Attack", "Release", "Vel Sens", "Base Note", "Flip Note", "Flip Seed"]
SOUND_CHOICES = [("Filter", 4), ("Bit Crush", 6), ("Lo-Fi Rate", 6), ("Choke", 2)]


def head(g, background):
    g.picture(background)
    g.value("Title", 312, 8, 392, 42, 34, INK, LEFT, "SemiBold")
    g.value("Tempo", 782, 8, 80, 42, 36, INK)
    g.value("Key", 912, 8, 100, 42, 34, INK)
    g.switch("play", "Play Flip")


def loop(g, size):
    """The loop: 64 columns that carry their chop's colour, how loud it is there, and the chop's number where it starts."""
    q = g.pics["tint_" + size]
    for name, param in (("tint_", "Tint %d"), ("bar_", "Bar %d"), ("num_", "Num %d")):
        for c in range(64):
            g.follow(name + size, param % (c + 1), x=q["x"] + c * q["w"])
    g.follow("spot_" + size, "Now Spot")
    for c in range(64):
        g.press("wave_" + size, "Wave Tap", c + 1, 65, q["x"] + c * q["w"], q["y"])


def do(g, name, what):
    g.press(name, "Do Tap", DO[what], DOS)


def tabs(g):
    # FLIP
    head(g, "bg_flip")
    g.value("Chops", 150, 70, 300, 28, 28, SOFT, LEFT, "SemiBold")
    g.value("Flip Name", 176, 252, 800, 34, 36, INK, LEFT)
    loop(g, "a")
    g.follow("nowstep", "Now Step")
    for i in range(16):
        x = 32 + i * 76
        g.follow("chop", "Step Chop %d" % (i + 1), x)
        for b in range(4):
            g.follow("sbar", "Step Bar %d" % (i * 4 + b + 1), x + 5 + b * 16)
        g.follow("pitch", "Step Pit %d" % (i + 1), x)
        g.follow("mark", "Step Mark %d" % (i + 1), x)
        g.picture("nowbox", [g.when(i + 1, 17, "Now Step")], x - 2)
        g.press("step", "Step Tap", i + 1, 17, x, 296)
    for i in range(4):
        g.pick("tool%d" % i, "Step Tool", i, 4)
    do(g, "newflip", "new")
    do(g, "back", "back")
    do(g, "clear", "clear")
    for i in range(7):
        g.press("flip%d" % i, "Flip Tap", i + 1, 8)
        g.picture("flip_lit%d" % i, [g.when(i + 1, 8, "Flip Lit")], FLIP_X[i], 564)
    g.switch("withmpc", "With MPC")
    yield g.tab(0, "FLIP")
    # CHOP
    head(g, "bg_chop")
    for i in range(7):
        q = g.pics["cut%d_off" % i]
        g.press("cut%d" % i, "Cut Tap", i + 1, 8)
        g.picture("cut_lit%d" % i, [g.when(i + 1, 8, "Cut Lit")], q["x"], q["y"])
    loop(g, "b")
    g.value("Picked", 190, 311, 130, 34, 34, INK, LEFT)
    g.value("Chop Start", 462, 311, 170, 34, 34, CYAN, LEFT)
    for i in range(8):
        g.press("nudge%d" % i, "Do Tap", NUDGE + i, DOS)
    for i, name in enumerate(CHOP_SLIDERS):
        q = g.pics["sl%d" % i]
        g.value(name, q["x"] + (90 if name in ("BPM", "Key Lock") else 160), q["y"] - 33, 176 if name in ("BPM", "Key Lock") else 106, 34, 32, INK, RIGHT)
        g.slide("sl%d" % i, name, "Horizontal")
    do(g, "bpm0", "half")
    do(g, "bpm1", "double")
    for i in range(8):
        g.pick("bank%d" % i, "Bank", i, 8)
    for i in range(16):
        x, y = 908 + (i % 4) * 86, 162 + (3 - (i >> 2)) * 91
        g.follow("pad", "Pad %d" % (i + 1), x, y)
        g.picture("padlit", [g.when(i + 1, 17, "Now Pad")], x, y)
        g.picture("padpick", [g.when(i + 1, 17, "Sel Pad")], x, y)
        g.press("padtap", "Pad Tap", i + 1, 17, x, y)
    for i in range(3):
        g.pick("mode%d" % i, "Play Mode", i, 3)
    yield g.tab(1, "CHOP")
    # RECIPES
    head(g, "bg_recipes")
    for i in range(21):
        q = g.pics["pack%d_off" % i]
        g.press("pack%d" % i, "Pack Tap", i + 1, 22)
        g.picture("pack_lit%d" % i, [g.when(i + 1, 22, "Pack Lit")], q["x"], q["y"])
    for r in range(5):
        y = 66 + r * 88
        g.picture("row_lit", [g.when(r + 1, 6, "Row Lit")], 508, y)
        g.value("Row Name %d" % (r + 1), 526, y + 6, 310, 40, 38, INK, LEFT)
        g.value("Row Tags %d" % (r + 1), 526, y + 44, 310, 30, 28, SOFT, LEFT, "SemiBold")
        for c in range(8):
            g.follow("cell", "Cell %d" % (r * 8 + c + 1), 844 + c * 42, y + 21)
        g.press("row", "Row Tap", r + 1, 6, 508, y)
    do(g, "rows_up", "rows_up")
    do(g, "rows_down", "rows_down")
    g.value("Recipe Page", 1192, 262, 76, 40, 30, SOFT)
    for name, what in (("surprise", "surprise"), ("surprise_all", "any"), ("back2", "back"), ("off", "off")):
        do(g, name, what)
    yield g.tab(2, "RECIPES")
    # FIND
    head(g, "bg_find")
    for i in range(12):
        x, y = 16 + (i // 6) * 592, 66 + (i % 6) * 78
        g.picture("file_lit", [g.when(i + 1, 13, "File Lit")], x, y)
        g.follow("kind", "Kind %d" % (i + 1), x + 14, y + 14)
        g.value("File %d" % (i + 1), x + 70, y + 8, 500, 56, 42, INK, LEFT)
        g.press("file", "File Tap", i + 1, 13, x, y)
    do(g, "files_up", "files_up")
    do(g, "files_down", "files_down")
    g.value("File Page", 1194, 280, 76, 40, 30, SOFT)
    g.value("Where", 34, 546, 560, 36, 32, INK, LEFT)
    g.value("Part", 34, 582, 560, 32, 28, SOFT, LEFT, "SemiBold")
    for name in ("part_back", "part_next", "folder_up", "drives", "refresh", "save_chops"):
        do(g, name, name)
    yield g.tab(3, "FIND")
    # SOUND
    head(g, "bg_sound")
    for i, name in enumerate(SOUND_SLIDERS):
        q = g.pics["fx%d" % i]
        g.value(name, q["x"] + 200, q["y"] - 38, 194, 38, 36, INK, RIGHT)
        g.slide("fx%d" % i, name, "Horizontal")
    for k, (name, count) in enumerate(SOUND_CHOICES):
        for i in range(count):
            g.pick("g%d_%d" % (k, i), name, i, count)
    g.switch("reverse", "Reverse")
    yield g.tab(4, "SOUND")


# The Q-Links, top row of knobs first. On an MPC with four knobs the top row comes up first.
QLINKS = [
    ["Flip", "Flip Seed", "Swing", "Volume", "Recipe Pack", "Recipe", "Pitch", "BPM", "Chop Mode", "Sensitivity", "Edit Chop", "Chop Start",
     "Play Flip", "With MPC", "Reverse", "Key Lock"],
    ["Edit Chop", "Chop Start", "Start Fine", "Bank", "Chop Mode", "Sensitivity", "Pitch", "BPM", "Key Lock", "Swing", "Volume", "Play Mode",
     "Sample", "Choke", "Reverse", "Base Note"],
    ["Recipe Pack", "Recipe", "Swing", "Volume", "Surprise Me", "Surprise All", "Pitch", "BPM", "Play Flip", "With MPC", "Flip", "Flip Seed"],
    ["Sample", "Chop Mode", "Sensitivity", "Volume", "BPM", "Key Lock", "Pitch", "Bank"],
    ["Cutoff", "Resonance", "Drive", "Filter", "Attack", "Release", "Vel Sens", "Volume", "Bit Crush", "Lo-Fi Rate", "Choke", "Play Mode",
     "Base Note", "Flip Note", "Flip Seed", "Reverse"]]
KNOB_ORDER = [13, 14, 15, 16, 9, 10, 11, 12, 5, 6, 7, 8, 1, 2, 3, 4]
# Lists for the pop-up menus. Only for values whose words never change: a list here replaces the plugin's own words, so
# Sample, Chop Mode, Key Lock, Flip and Recipe must not have one.
LISTS = ["Bank", "Play Mode", "Choke", "Reverse", "Filter", "Bit Crush", "Lo-Fi Rate", "Recipe Pack", "Play Flip", "With MPC"]


def knobs(index, names):
    at = dict(zip(KNOB_ORDER, names))
    return O(*[("Q-Link %d" % n, index[at[n]] if at.get(n) else -1) for n in range(1, 17)])


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    params = json.load(open(sys.argv[1]))["params"]
    choices = {p["name"]: p.get("choices") for p in params}
    g = Pages(params, json.load(open(os.path.join(HERE, "layout.json"))))
    pages = list(tabs(g))
    info = lambda: O(("version", 1), ("type", "CompleteDescription"))
    tui = O(("pageData", O(("version", 1),
                           ("componentDefinitions", O(("version", 2), ("importFiles", []),
                                                      ("localComponentDefinitions", [O(("key", k), ("value", v)) for k, v in g.defs]))),
                           ("replacementStrings", [O(("key", g.p(n)), ("value", choices[n])) for n in sorted(LISTS, key=g.index.get)]),
                           ("info", info()), ("tabs", pages))))
    ql = O(("version", 4), ("info", info()),
           ("Screen Mode Q-Links", O(("version", 4), ("map", [O(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                                                               ("Q-Links", knobs(g.index, n))) for i, n in enumerate(QLINKS)]))),
           ("Program Mode Q-Links", knobs(g.index, QLINKS[0])))
    dest = os.path.join(PLUGIN, "skins")
    shutil.rmtree(dest, ignore_errors=True)
    shutil.copytree(os.path.join(HERE, "images"), dest)
    open(os.path.join(dest, "TUI.json"), "w").write(dump_pairs(tui) + "\n")
    open(os.path.join(dest, "Q-Links.json"), "w").write(dump_pairs(ql) + "\n")
    used = open(os.path.join(dest, "TUI.json")).read()
    spare = [f for f in os.listdir(dest) if f.endswith(".png") and '"%s"' % f not in used]
    print("skins written to", dest, "- unused pictures:", spare or "none")


if __name__ == "__main__":
    main()
