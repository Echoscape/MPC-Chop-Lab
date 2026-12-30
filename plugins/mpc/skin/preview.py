#!/usr/bin/env python3
"""Draws Chop Lab's touch pages from skins/ as the MPC would lay them out: PARAMS=params.json TITILLIUM=fonts python3 skin/preview.py <out folder> [Param=0..1 ...]"""
import json, os, sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKIN = os.path.join(ROOT, "skins")
page = json.load(open(os.path.join(SKIN, "TUI.json")))["pageData"]
defs = {d["key"]: d["value"] for d in page["componentDefinitions"]["localComponentDefinitions"]}
params = json.load(open(os.environ.get("PARAMS", os.path.join(ROOT, "build", "params.json"))))["params"]
for a in sys.argv[2:]:
    k, v = a.split("=")
    p = next(p for p in params if p["name"] == k)
    if ":" in v: v, p["display"] = v.split(":", 1)
    p["default"] = float(v)
strings = {r["key"]: r["value"] for r in page["replacementStrings"]}
FONT = os.environ.get("TITILLIUM", "")          # folder with TitilliumWeb-Bold.ttf and TitilliumWeb-SemiBold.ttf
pics = {}


def pic(name):
    if name not in pics: pics[name] = Image.open(os.path.join(SKIN, name)).convert("RGBA")
    return pics[name]


def param(h, remap):
    h = remap.get(h, h).replace("ResetOnGestureEnd/", "")
    return h, params[int(h.split()[1])]


def shown(b):
    for h in b.get("additionalInvalidatingHandles", []):
        _, i, n, h = h.split("/")
        if round(param(h, {})[1]["default"] * (int(n) - 1)) != int(i): return False
    return b["whenVisible"] == "Always"


def text(im, st, s, x, y, w, h):
    # the MPC's font heights span ascent + descent, 1.52 times Titillium's em
    f = ImageFont.truetype(os.path.join(FONT, "TitilliumWeb-%s.ttf" % st["font"]["style"]), round(st["font"]["height"] / 1.52))
    d = ImageDraw.Draw(im)
    tw = d.textlength(s, font=f)
    if tw > w: print("too wide:", s, round(tw), ">", w)
    j = st["justification"]
    c = st["colour"]
    d.text((x if j.startswith("left") else x + w - tw if j.startswith("right") else x + (w - tw) / 2, y + h / 2), s, font=f, anchor="lm", fill="#" + c[2:])


def draw(im, e, ox, oy, remap):
    b = e["bounds"]
    if not shown(b): return
    x, y, w, h = map(int, b["bounds"].split()); x += ox; y += oy
    t, d = e["componentData"]["type"], e["componentData"]["data"]
    m = {r["key"]: remap.get(r["value"], r["value"]) for r in e["handle remapping"]["map"]}
    if t in defs:
        for c in defs[t]["componentsData"]: draw(im, c, x, y, m or remap)
    elif t == "Label" or d.get("knobType") == "ValueSlider":
        k, p = param(d["handleName"], remap)
        s = strings[k][round(p["default"] * (len(strings[k]) - 1))] if k in strings else (p["display"] + (" " + p["label"] if p["label"] else ""))
        text(im, d["textStyle"], s, x, y, w, h)
    elif d.get("numFrames"):
        s, p = pic(d.get("image") or d["filmStrip"]), param(d["handleName"], remap)[1]
        k = round(p["default"] * (d["numFrames"] - 1)); fh = s.height // d["numFrames"]
        im.alpha_composite(s.crop((0, k * fh, s.width, (k + 1) * fh)), (x, y))
    elif t == "Image": im.alpha_composite(pic(d["image"]), (x, y))
    elif t == "Button":
        p = param(d["handleName"], remap)[1]
        im.alpha_composite(pic(d["onImage" if round(p["default"] * (max(2, d["numButtonsInGroup"]) - 1)) == d["buttonId"] else "offImage"]), (x, y))


os.makedirs(sys.argv[1], exist_ok=True)
for tab in page["tabs"]:
    im = Image.new("RGBA", (1280, 628))
    for e in tab["componentDefinition"]["componentsData"]: draw(im, e, 0, 0, {})
    im.convert("RGB").save(os.path.join(sys.argv[1], "%s.png" % tab["tabName"].lower().replace(" ", "-")))
