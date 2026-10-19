#!/usr/bin/env python3
"""Rebuilds scores/*.abc from the reference MIDIs and checks each one against its
reference, note by note (onset, pitch and length on the grid).

The references are not in git (references/, see sources.csv for where each came from).
Every song below is the exact recipe: which part of which file, which bars, and how it
was adapted (transposed, octave doubling dropped, short gaps closed, a pickup).

  python3 make_scores.py [slug...]
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
M = os.path.join(HERE, "..", "..", "tools", "songcheck", "midiref.py")

# slug, reference, part (track[:channel], "a+b" merged, "all"), bars, ABC header, adaptation
SONGS = [
    dict(slug="the_entertainer", ref="entertainer.mid", part="1", bars="5-20",
         head=dict(key="C", title="The Entertainer (A strain)", composer="Scott Joplin", tempo=72),
         opts=dict(pickup=2, dedouble=True)),
    dict(slug="seven_nation_army", ref="seven_nation_army.mid", part="2:0", bars="1-8",
         head=dict(key="Em", title="Seven Nation Army (riff)", composer="The White Stripes", tempo=124),
         opts=dict(transpose=12, legato=2, bass=True)),
    dict(slug="du_hast", ref="du_hast.mid", part="0:4", bars="10-17",
         head=dict(key="Em", title="Du hast (riff)", composer="Rammstein", tempo=120),
         opts=dict(transpose=12, bass=True)),
    dict(slug="bella_ciao", ref="bella_ciao.mid", part="5:3", bars="3-10",
         head=dict(key="Cm", title="Bella Ciao", composer="Traditional (Italian)", tempo=120),
         opts=dict(legato=1)),
    dict(slug="megalovania", ref="megalovania.mid", part="2:0", bars="1-4",
         head=dict(key="Dm", title="Megalovania (opening)", composer="Toby Fox", tempo=120),
         opts=dict(legato=1)),
    dict(slug="mission_impossible", ref="mission_impossible.mid", part="2:2", bars="4-13",
         head=dict(key="Gm", title="Mission: Impossible (bass riff)", composer="Lalo Schifrin", tempo=95,
                   meter="5/4"),
         opts=dict(transpose=12, legato=2, bass=True)),
    dict(slug="sweet_dreams", ref="sweet_dreams.mid", part="5:1", bars="3-10",
         head=dict(key="Cm", title="Sweet Dreams (bass riff)", composer="Eurythmics", tempo=120),
         opts=dict(transpose=15, legato=1, bass=True)),
    dict(slug="oye_como_va", ref="oye_como_va.mid", part="0:1", bars="2-9",
         head=dict(key="Am", title="Oye Como Va (bass riff)", composer="Tito Puente", tempo=124),
         opts=dict(legato=6, bass=True)),
    dict(slug="pink_panther", ref="pink_panther.mid", part="1:0", bars="10-16",
         head=dict(key="Em", title="The Pink Panther Theme", composer="Henry Mancini", tempo=111),
         opts=dict(transpose=12, pickup=1, legato=2)),
]


def args(d):
    out = []
    for k, v in d.items():
        if v is True:
            out.append("--" + k)
        elif v not in (False, None):
            out += ["--" + k, str(v)]
    return out


def build(s):
    ref = os.path.join(HERE, "references", s["ref"])
    abc = os.path.join(HERE, "scores", s["slug"] + ".abc")
    if not os.path.exists(ref):
        print(f"missing   {s['slug']}: reference {s['ref']} not here (see sources.csv)")
        return 0
    text = subprocess.run(["python3", M, "abc", ref, s["part"], s["bars"]] + args(s["head"]) + args(s["opts"]),
                          capture_output=True, text=True, check=True).stdout
    open(abc, "w").write(text)
    v = subprocess.run(["python3", M, "verify", abc, ref, s["part"], s["bars"]] + args(s["opts"]),
                       capture_output=True, text=True)
    open(os.path.join(HERE, "validation", s["slug"] + ".verify.txt"), "w").write(v.stdout + v.stderr)
    first = (v.stdout.splitlines() or ["?"])[0]
    print(("verified  " if v.returncode == 0 else "DIFFERENT ") + f"{s['slug']}: {first}")
    if v.returncode:
        print(v.stdout + v.stderr)
    return v.returncode


if __name__ == "__main__":
    want = set(sys.argv[1:])
    sys.exit(1 if sum(build(s) for s in SONGS if not want or s["slug"] in want) else 0)
