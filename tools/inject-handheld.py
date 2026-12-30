#!/usr/bin/env python3
"""Copies the audio editor, handheld modes, loop sources, chop recipes and drum breaks into web/index.html, inside the app's script block (just before it closes):
web/handheld.js (compact, button-only: ANBERNIC RG Rotate) and web/handheld-go.js (touch + controller: Lenovo Legion Go S).
Run it after editing either file. Safe to run again: it replaces the previous copies."""
import os, re
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
html_p = os.path.join(root, "web", "index.html")
html = open(html_p, encoding="utf-8").read()
for name, tag in (("audio.js", "AUDIO"), ("handheld.js", "HANDHELD"), ("handheld-go.js", "GO"), ("loops.js", "LOOPS"), ("recipes.js", "RECIPES"), ("breaks.js", "BREAKS")):
    js = open(os.path.join(root, "web", name), encoding="utf-8").read().strip() + "\n"
    html = re.sub(r"/\* ===== %s BEGIN =====.*?/\* ===== %s END ===== \*/\n?" % (tag, tag), "", html, flags=re.S)
    end = html.rfind("}\n</script>")
    if end < 0:
        raise SystemExit("index.html: could not find the end of the app's script block")
    html = html[:end] + js + html[end:]
# controller triggers pass a velocity to the pad
html = html.replace("function hitPad(gi,fromSeq){S.selPad=gi;playPad(gi,0,undefined,undefined,true);",
                    "function hitPad(gi,fromSeq,vel){S.selPad=gi;playPad(gi,0,vel,undefined,true);")
# the loaded sample keeps its loop credit; the export writes CREDITS.txt; credited loops show a © in the library
def sub(old, new):
    global html
    if new in html: return
    if old not in html: raise SystemExit("index.html: hook not found: " + old[:60])
    html = html.replace(old, new, 1)
sub("S.cur={name:it.name,buf:it.buf,orig:it.buf,bpm:it.bpm,key:it.key,an:it.an};",
    "S.cur={name:it.name,buf:it.buf,orig:it.buf,bpm:it.bpm,key:it.key,an:it.an,credit:it.credit||null};")
sub("  add('README.txt',", "  if(S.cur&&S.cur.credit&&window.__loops)add('CREDITS.txt',window.__loops.creditText());add('README.txt',")
sub('<span class="mut hm">${esc(i.src)}</span>', '<span class="mut hm" title="${esc(i.credit&&window.__loops?window.__loops.creditLine(i.credit):i.src)}">${esc(i.src)}${i.credit?\' ©\':\'\'}</span>')
open(html_p, "w", encoding="utf-8").write(html)
print("handheld modes copied into web/index.html")
