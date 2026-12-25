#!/usr/bin/env python3
"""Copies web/handheld.js into web/index.html, inside the app's script block (just before it closes).
Run it after editing handheld.js. Safe to run again: it replaces the previous copy."""
import os, re
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
html_p, js_p = os.path.join(root, "web", "index.html"), os.path.join(root, "web", "handheld.js")
html, js = open(html_p, encoding="utf-8").read(), open(js_p, encoding="utf-8").read().strip() + "\n"
html = re.sub(r"/\* ===== HANDHELD BEGIN =====.*?/\* ===== HANDHELD END ===== \*/\n?", "", html, flags=re.S)
end = html.rfind("}\n</script>")
if end < 0:
    raise SystemExit("index.html: could not find the end of the app's script block")
open(html_p, "w", encoding="utf-8").write(html[:end] + js + html[end:])
print("handheld mode copied into web/index.html")
