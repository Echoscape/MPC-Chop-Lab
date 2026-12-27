#!/usr/bin/env python3
"""Copies the handheld modes into web/index.html, inside the app's script block (just before it closes):
web/handheld.js (compact, button-only: ANBERNIC RG Rotate) and web/handheld-go.js (touch + controller: Lenovo Legion Go S).
Run it after editing either file. Safe to run again: it replaces the previous copies."""
import os, re
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
html_p = os.path.join(root, "web", "index.html")
html = open(html_p, encoding="utf-8").read()
for name, tag in (("handheld.js", "HANDHELD"), ("handheld-go.js", "GO")):
    js = open(os.path.join(root, "web", name), encoding="utf-8").read().strip() + "\n"
    html = re.sub(r"/\* ===== %s BEGIN =====.*?/\* ===== %s END ===== \*/\n?" % (tag, tag), "", html, flags=re.S)
    end = html.rfind("}\n</script>")
    if end < 0:
        raise SystemExit("index.html: could not find the end of the app's script block")
    html = html[:end] + js + html[end:]
# controller triggers pass a velocity to the pad
html = html.replace("function hitPad(gi,fromSeq){S.selPad=gi;playPad(gi,0,undefined,undefined,true);",
                    "function hitPad(gi,fromSeq,vel){S.selPad=gi;playPad(gi,0,vel,undefined,true);")
open(html_p, "w", encoding="utf-8").write(html)
print("handheld modes copied into web/index.html")
