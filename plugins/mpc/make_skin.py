#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Regenerates skins/ (the MPC touch pages) from ui.json.

  make_skin.py <MPC Plugin SDK folder> <params.json from the SDK's host_sim dump>

It runs the SDK's gen_ui.py and then does two things gen_ui.py can't:
 - Texts that change while the plugin runs (your sample names, the slice count, the detected key, "Recipe")
   are kept live. gen_ui.py would freeze whatever was in params.json into the skin.
 - The value texts are made small enough for names, and the RECIPES page gets a large read-out.
"""
import json, os, subprocess, sys, tempfile

LIVE = {"Sample", "Chop Mode", "Key Lock", "Flip"}
here = os.path.dirname(os.path.abspath(__file__))
sdk, params_path = sys.argv[1], sys.argv[2]

params = json.load(open(params_path))
index = {}
for p in params["params"]:
    index[p["name"]] = p["index"]
    if p["name"] in LIVE:
        p["kind"], p["choices"] = "float", []
with tempfile.TemporaryDirectory() as tmp:
    f = os.path.join(tmp, "params.json")
    json.dump(params, open(f, "w"))
    subprocess.check_call([sys.executable, os.path.join(sdk, "tools", "gen_ui.py"), "--params", f,
                           "--ui", os.path.join(here, "ui.json"), "--out", os.path.join(here, "skins"), "--kit-cache", tmp, "--quiet"])

path = os.path.join(here, "skins", "TUI.json")
tui = json.load(open(path))
page = tui["pageData"]
for d in page["componentDefinitions"]["localComponentDefinitions"]:
    if d["key"].startswith("knob") and "overlay" not in d["key"]:
        for c in d["value"]["componentsData"]:
            if c["componentData"]["name"] == "value":
                c["componentData"]["data"]["textStyle"]["font"]["height"] = 23.0

def label(name, kind, param, bounds, colour, height, text=None):
    data = {"version": 1, "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Regular", "height": height},
            "colour": colour, "justification": "left", "case": "Original"}, "type": kind, "handleName": "Data"}
    if text is not None:
        data["text"] = text
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": "Label", "data": data},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % index[param]}] if param else []},
            "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                       "boundsType": "Absolute", "bounds": bounds}}

recipes = [t for t in page["tabs"] if t["tabName"] == "RECIPES"][0]
recipes["componentDefinition"]["componentsData"] += [
    label("now recipe", "Name", "Recipe", "38 372 560 34", "ff8a8a8c", 26.0),
    label("now recipe value", "Value", "Recipe", "38 408 590 64", "ffff4fb0", 50.0),
    label("now sample", "Name", "Sample", "678 372 560 34", "ff8a8a8c", 26.0),
    label("now sample value", "Value", "Sample", "678 408 590 64", "ffffffff", 40.0),
    label("hint", "Text", None, "38 510 1200 40", "ff8a8a8c", 26.0,
          "Hold the Flip Note (C0 unless you change it) to hear the recipe play."),
]
with open(path, "w") as fh:
    json.dump(tui, fh, indent=2, ensure_ascii=False)
    fh.write("\n")
