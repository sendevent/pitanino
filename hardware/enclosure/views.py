"""A views sheet: the assembled case from several sides, opened up, and alone the boards with internal
cuts (back, face, chin, left side, base), each from the face where the cuts are. Renders with render.py's
painter from out/mesh.json into out/views/*.png and prints them to out/views.pdf (Chrome)."""
import json
import os
import shutil
import subprocess

import render

OUT = render.OUT
VDIR = os.path.join(OUT, "views")

ASSEMBLED = [
    ("front 3/4, with the ears", dict(az=32, el=22)),
    ("back 3/4", dict(az=214, el=24)),
    ("left 3/4: the brass screws", dict(az=300, el=18, hide=("Ear", "Speaker"))),
    ("from below: the base's 4 countersunk screws", dict(az=30, el=-38, hide=("Ear", "Speaker"))),
]
OPENED = [
    ("exploded", dict(az=36, el=26, explode=1.0)),
    ("right side off: the section", dict(az=90, el=0, hide=("Side_right", "Ear_", "Speaker_right"))),
    ("base lifted off, from below: the bar with the amp strip, the terminal screws reachable", dict(az=30, el=-40, hide=("Base", "Ear", "Speaker", "ESP32", "OTG_plug"))),
    ("base alone with the board, from above: the OTG plug at the port end", dict(az=30, el=50, only=("Base", "ESP32", "OTG_plug", "Ear_foot", "Ear_plate"))),
]
PARTS = [
    ("BACK, inside: nothing cut; the tab holes, the socket hole and the lead hole come through", "Back", dict(az=25, el=22)),
    ("BACK, from behind: the plates' 2 pilots and 2 tab holes each, the socket hole, the lead hole", "Back", dict(az=205, el=18)),
    ("BAR, from above: the amp strip's 2 pilots; 2 dowel holes in each end", "Bar", dict(az=25, el=35)),
    ("FACE, inside: the display dado and its 4 pilots, the window", "Face", dict(az=200, el=-28)),
    ("FACE, front: the bevelled foot and top end", "Face", dict(az=25, el=12)),
    ("CHIN, inside: the pot pockets, the switch pocket", "Chin", dict(az=205, el=22)),
    ("CHIN, front: the shaft and switch holes", "Chin", dict(az=22, el=14)),
    ("LEFT SIDE, inside: the bar's 2 dowel holes", "Side_left", dict(az=70, el=18)),
    ("LEFT SIDE, outside: the 6 brass screws", "Side_left", dict(az=290, el=18)),
    ("BASE, from above: the ear inserts and the perfboard pilots", "Base", dict(az=30, el=55)),
    ("BASE, from below: the 4 countersinks", "Base", dict(az=30, el=-55)),
]

CSS = """
 @page { size: A4; margin: 10mm; }
 body { font: 8.5pt/1.25 "DejaVu Sans", Arial, sans-serif; color: #000; margin: 0; }
 section { break-after: page; }
 section:last-child { break-after: auto; }
 h2 { font-size: 10.5pt; margin: 0 0 2mm; }
 .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 3mm 4mm; }
 figure { margin: 0; break-inside: avoid; }
 figure img { width: 100%; display: block; border: 0.2mm solid #999; }
 figcaption { font-size: 7.8pt; margin: 0.5mm 0 0; }
"""


def shoot(parts, name, spec):
    only = spec.pop("only", None)
    sel = [p for p in parts if only is None or any(p["name"].startswith(o) for o in only)]
    render.view(sel, fname=os.path.join("views", name), grey=True, edges=True, **spec)
    return name


def main():
    os.makedirs(VDIR, exist_ok=True)
    with open(os.path.join(OUT, "mesh.json")) as f:
        parts = json.load(f)
    sections = []
    for title, group in (("Assembled", ASSEMBLED), ("Opened", OPENED)):
        figs = []
        for i, (cap, spec) in enumerate(group):
            fn = shoot(parts, f"{title.lower()}_{i + 1}.png", dict(spec))
            figs.append(f"<figure><img src='views/{fn}'><figcaption>{cap}</figcaption></figure>")
        sections.append(f"<section><h2>{title}</h2><div class='grid'>{''.join(figs)}</div></section>")
    figs = []
    for i, (cap, part, spec) in enumerate(PARTS):
        fn = shoot([p for p in parts if p["name"] == part], f"part_{i + 1}.png", dict(spec))
        figs.append(f"<figure><img src='views/{fn}'><figcaption>{cap}</figcaption></figure>")
    for i in range(0, len(figs), 6):
        sections.append(f"<section><h2>Boards with internal cuts{' (continued)' if i else ''}</h2><div class='grid'>{''.join(figs[i:i + 6])}</div></section>")
    html_path = os.path.join(OUT, "views.html")
    with open(html_path, "w") as f:
        f.write('<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: views</title>'
                f"<style>{CSS}</style></head><body>{''.join(sections)}</body></html>")
    print(f"wrote {html_path}")
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    if not chrome:
        print("no Chrome: views.pdf not written")
        return
    pdf = os.path.join(OUT, "views.pdf")
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--allow-file-access-from-files",
                    f"--print-to-pdf={pdf}", "file://" + os.path.abspath(html_path)], check=True, capture_output=True)
    print(f"wrote {pdf}")


if __name__ == "__main__":
    main()
