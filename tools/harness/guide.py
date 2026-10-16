"""The rebuild guide (hardware/harness/guide.html): a printable, step-by-step page that
moves the build from the main board to the spare one connection at a time, in stages
that can each be tested. Its wire steps come from the same model as the checklist."""

# Which stage each wire piece belongs to: (wire id, leg index) -> stage; default by id
STAGE_OF_LEG = {("P4", 2): "C", ("P5", 2): "C", ("P5", 3): "D"}
STAGE_OF_WIRE = {"G1": "A", "G2": "A", "G3": "A", "G4": "A", "P1": "A", "P2": "A", "P3": "A",
                 "P4": "B", "P5": "B", "K1": "D", "K2": "D", "A1": "E", "A2": "E", "A3": "E",
                 "S1": "E", "S2": "E"}

STAGES = [
    ("A", "Amp strip and power", """
<p>The old power wiring goes first: the adapter / switch wires on the main board's 5V and GND
pins and the amps' VIN / GND wires. Cut them at the main board, unsolder them at the amps
and the switch. Then build the amp strip's power.</p>""",
     ["<b>Test A:</b> switch off, adapter in. Switch on: amp L VIN-GND and amp R VIN-GND read about "
      "5 V. Switch off: 0 V. Adapter out again."]),
    ("B", "ESP32 power", """
<p>The two power wires to the spare end in a splice next to it: one short piece on to the pin,
the others (stages C, D) on to the display and the knob. Solder the branches when you get to
them; tape a splice's open end meanwhile. Heat-shrink or tape each splice when it is complete.
C2 (if you have one): straight onto the spare's 5V and GND pins, stripe to GND.</p>""",
     ["<b>Test B:</b> adapter in, switch on: the spare's red LED lights, its 3V3 pin reads about "
      "3.3 V. Nothing else happens yet. Switch off."]),
    ("C", "Display", """
<p>One display pin at a time: unsolder its old wire (cut the other end at the main board), solder
the new one. MOSI, SCK and MISO each have a second short piece at the display (to T_DIN, T_CLK,
T_DO). Twist the bundle loosely and tape it every 5-7 cm when all are on.</p>""",
     ["<b>Test C:</b> power on: the home screen. Tap a button: touch works (taps off target: "
      "Settings &gt; Touch, calibrate). Switch off."]),
    ("D", "Knob", "<p>The same, one pin at a time.</p>",
     ["<b>Test D:</b> power on, turn the knob: the volume pop-up follows it from 0 to max."]),
    ("E", "Amps and speakers", """
<p>I2S: one wire from the spare to amp L, then a short piece on to amp R. GAIN to GND was done in
stage A. Speakers: amp OUT+ to the speaker's + (marked in step 1), OUT- to -.</p>""",
     ["<b>Test E:</b> power on: the start-up chime from both speakers. Play loud low notes with the "
      "speakers side by side facing you, then swap one speaker's two wires for a moment: the way with "
      "<b>more bass</b> is right (it should be + to +)."]),
]


def stage(wid, k):
    return STAGE_OF_LEG.get((wid, k), STAGE_OF_WIRE.get(wid, "C" if wid.startswith("D") else "?"))


def old_wire(leg, done):
    """What to take off before this piece goes on (each old wire named once: done)."""
    a, b = leg["from"], leg["to"]
    out = []
    if a.startswith("ESP ") and a not in done:
        out.append(f"cut the old wire(s) at the main board's {a[4:]}")
        done.add(a)
    for end in (a, b):
        # GAIN and SD had no wire before; the speakers keep their leads (only re-screwed)
        if end in done or end.endswith((" GAIN", " SD")) or end.startswith("speaker") or end.endswith(("OUT+", "OUT-")):
            continue
        if end.startswith(("display", "knob", "amp L", "amp R")):
            out.append(f"unsolder the old wire from {end}")
            done.add(end)
    return "; ".join(out) if out else "&ndash;"


def guide_html(m, core_names):
    rows_by_stage = {s[0]: [] for s in STAGES}
    done = set()
    order = sorted(((stage(w["id"], k), n, k, w) for n, w in enumerate(m["wires"]) for k in range(len(w["legs"]))),
                   key=lambda t: ("ABCDE".index(t[0]), t[1], t[2]))
    for st, _, k, w in order:
        leg = w["legs"][k]
        rows_by_stage[st].append(row(w, k, leg, old_wire(leg, done), core_names))
    return page(rows_by_stage)


def row(w, k, leg, old, core_names):
    two = " <b>pair</b> (+ its white, twisted)" if leg["double"] else ""
    return (f"<tr><td class='id'>{w['id']}{'' if k == 0 else '&#x2514;'}</td>"
            f"<td class='old'>{old}</td>"
            f"<td><span class='sw' style='background:{w['color']}'></span>{core_names[w['core']]}{two}"
            f"<div class='lab'>{leg['flag']}</div></td>"
            f"<td>{leg['from']} &rarr; {leg['to']}</td><td class='num'>{leg['cut']}</td>"
            + "".join("<td class='box'>&#9744;</td>" for _ in range(4)) + "</tr>")


def page(rows_by_stage):
    stages = []
    for key, title, intro, tests in STAGES:
        stages.append(f"""
<h3>Stage {key}: {title}</h3>{intro}
<table class="moves"><colgroup><col style="width:10mm"><col style="width:40mm"><col style="width:42mm">
<col><col style="width:10mm"><col style="width:9mm"><col style="width:9mm"><col style="width:9mm"><col style="width:9mm"></colgroup>
<thead><tr><th>#</th><th>Old wire off</th><th>New wire (flag text)</th><th>From &rarr; to</th><th>mm</th>
<th>old off</th><th>cut</th><th>sol&shy;dered</th><th>beep</th></tr></thead>
<tbody>{''.join(rows_by_stage[key])}</tbody></table>
{''.join(f'<p class="test">&#9744; {t}</p>' for t in tests)}""")
    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano v2 rebuild guide</title>
<style>
 @page {{ size: A4; margin: 11mm 10mm; }}
 body {{ font: 10.5pt/1.35 system-ui, sans-serif; margin: 0; }}
 h1 {{ font-size: 16pt; margin: 0 0 1mm; }} h2 {{ font-size: 13pt; margin: 6mm 0 1.5mm; border-bottom: 0.4mm solid #000; }}
 h3 {{ font-size: 11.5pt; margin: 5mm 0 1mm; }}
 p {{ margin: 1mm 0; }} ul.ck {{ list-style: none; padding-left: 0; margin: 1mm 0; }}
 ul.ck li {{ padding-left: 7mm; text-indent: -7mm; margin: 1.3mm 0; }}
 ul.ck li::before {{ content: "\\2610"; font-size: 13pt; display: inline-block; width: 7mm; text-indent: 0; }}
 .rules {{ border: 0.4mm solid #000; padding: 2mm 3mm; margin: 2mm 0; }}
 table {{ border-collapse: collapse; width: 100%; table-layout: fixed; }}
 th, td {{ border: 0.3mm solid #444; padding: 1mm 1.4mm; vertical-align: middle; }}
 th {{ background: #eee; font-size: 8.5pt; }}
 td.id {{ font-weight: 700; text-align: center; }} td.old {{ font-size: 9pt; color: #333; }}
 td.num {{ text-align: right; }} td.box {{ text-align: center; font-size: 14pt; }}
 .lab {{ font: 8.5pt ui-monospace, monospace; margin-top: 0.6mm; }}
 .sw {{ display: inline-block; width: 3mm; height: 3mm; border: 0.2mm solid #000; margin-right: 1mm; vertical-align: -0.4mm; }}
 .test {{ border: 0.3mm solid #000; background: #f4f4f4; padding: 1.5mm 2mm; margin: 2mm 0 0; }}
 .blank {{ display: inline-block; width: 16mm; border-bottom: 0.3mm solid #000; }}
 tr, .test, li {{ page-break-inside: avoid; }} h2, h3 {{ page-break-after: avoid; }}
</style></head><body>
<h1>Pytanyano v2: rebuild on the spare board</h1>
<p>Moves the build from the main board (faulty Wi-Fi radio) to the spare, one connection at a
time, in stages you test as you go. The wire numbers are the rows of <b>checklist.html</b>
(lengths, tape flags); the 3D view <b>harness.html</b> shows where each wire runs.</p>
<div class="rules"><b>Rules:</b> adapter out of the wall whenever you solder &middot; never the laptop
in the "USB" port while the adapter is on &middot; Cat6 insulation melts easily: quick joints &middot;
don't go on until a stage's test passes.</div>

<h2>1. Measure the speakers</h2>
<ul class="ck">
<li><b>Resistance</b> (speaker off its amp, multimeter on 200 &Omega;): left <span class="blank"></span> &Omega;,
right <span class="blank"></span> &Omega;. 3-4 &Omega; = 4 &Omega; speaker (best, ~3 W); 6-7 &Omega; = 8 &Omega;
(~1.8 W, fine); 12 &Omega; or more = 16 &Omega; (stays quiet).</li>
<li><b>Polarity:</b> red dot, "+" or the wider tab. Unmarked: touch a 1.5 V battery to it for a moment; the cone
moves <b>out</b> = the battery's + is on the speaker's +. Mark + on both with a pen.</li>
<li>The leads reach the amps: left ~50 cm, right ~30 cm. Short: add speaker wire.</li>
</ul>

<h2>2. Before the first joint</h2>
<ul class="ck">
<li><b>Adapter:</b> plugged in, multimeter on DC volts across its two wires (about 5.1-5.6 V): mark the +.</li>
<li><b>Display module:</b> its jumper <b>J1 is open</b> (VCC is 5 V here; J1 shorted would kill it).</li>
<li><b>Knob module:</b> note its pin labels (VCC / OUT / GND, or + / S / -).</li>
<li><b>Capacitors</b> (only if you find them; the build works without): C1 ~1000 &micro;F at the amps,
C2 ~220 &micro;F at the spare, 10 V or more. The stripe is the - leg (to GND).</li>
<li><b>Spare's firmware:</b> it runs a test build now. Before stage B's test it needs the real one:
spare on the laptop's "USB" port, BOOT + RST, tell me (<code>./build.sh flash-usb main --with-piano</code>).</li>
<li><b>USB-OTG mod on the spare</b> (the keyboard's 5 V), after the flashing: short the <b>middle</b>
of the three diodes stacked next to its "USB" port, like on the main board. Leave the bottom one (IN-OUT)
alone. Check: "USB" VBUS beeps to the 5V rail (left ends of the diodes); the IN-OUT diode still reads
0.2-0.4 V in diode mode. From now on: flash with the adapter off and the keyboard out.</li>
<li>Photos of the old setup from above and close up: what was where, if anything is unclear later.</li>
</ul>

<h2>3. Place the spare next to the main board</h2>
<ul class="ck">
<li>Spare on its own perfboard that <b>ends before the antenna</b> (antenna past the edge), USB-C ports at the
edge that will face the box's back wall. Solder the four corner pins only: all wiring goes on the spare's
top face.</li>
<li>Put it beside the main board, the same way round (signal header towards the display), so each wire
moves straight across. The final layout: the 3D view's top view.</li>
<li>Amp strip: both amps headers to the front, terminals at the back; 5V and GND rails along the strip
(bare wire or solder bridges), C1 across them at the right end if you have it.</li>
</ul>

<h2>4. Move the wires, stage by stage</h2>
<p><b>Make each stage's bundle first, then move the wires.</b> At the start of a stage, cut all
of its pieces and flag them. Lay them side by side with the ESP32 ends level, tape them
together 5 cm from that end, and twist the rest loosely, about one turn per 4 cm. Each wire
leaves the bundle where the 3D view shows it, about 5 cm before its pin. Tape the bundle every
5-7 cm, and just before each place where a wire leaves it. Leave the last 4-5 cm of every end
untwisted, so each wire can still reach its own pin. The moving stays one wire at a time: the
new wire is just already part of the bundle. Twisting uses about 3% of the length; the cut lengths
include 15% slack. Power pairs (the solid core + its own white, kept together) and the speaker leads: twist them tighter, by hand
or with a drill (one end in the chuck, the other in a vice, spin slowly).</p>
<p>For each row: take the old wire off (cut it ~1 cm from the main board, unsolder it from the part),
cut the new piece to length, strip 8 mm at each end, tape its flag on, solder it, beep it end to end
(and check it does <b>not</b> beep to its neighbours). &#x2514; = a branch: it starts where the row above ends.</p>
{''.join(stages)}

<h2>5. Everything together</h2>
<ul class="ck">
<li>Keyboard into the spare's "USB" port, its POWER switch on: its name on the screen, keys play;
Follow and Game work; the knob works while playing.</li>
<li>Wi-Fi: the status icon connects (the point of the whole move).</li>
<li>Loud chords at full volume for a minute: no resets, no crackle. Too quiet or distorted: tell me.</li>
</ul>

<h2>6. Tidy up</h2>
<ul class="ck">
<li>All rows ticked and beeped; nothing left on the main board but cut ends.</li>
<li>Bundles twisted and taped, a loop of slack near each joint, nothing within 1 cm of the antenna.</li>
<li>Boards fixed (standoffs / hot glue); USB-C ports at the back edge for the box.</li>
</ul>
</body></html>
"""
