# Enclosure: "Doorstop v5", a wooden cube

The case for the screen, board and amps. It is a 126 × 81 × 100 mm box in solid hardwood
(beech or oak), 18 mm everywhere, the thinnest board the shop sells:
- the screen (with its carrier perfboard) in a dado across the inside of a face leaning back
  26.6°, so it sits 6 mm behind the surface;
- the knob (right) and the on/off switch (left) on the vertical "chin" below it;
- a slot on the left side for the ESP32's USB port (the keyboard; the board is a USB host
  with the OTG jumper closed and flashes over the air, so the UART port stays inside). The
  board's port end sits in a notch inside that wall, so the plug passes only 6 mm of wood;
- on the back, a window for the amp strip's two screw terminals, tall enough to reach their
  screws with a screwdriver from behind, so the speaker leads clamp in from outside; and a
  grommet hole for the 5 V adapter's lead.

It sits on a base board with a clamp lip in front. The two TV speakers are external; the
base's wings and the "ears" that would hold them are an optional add-on.

The design rules:
- **No glue:** the sides are screwed into the edges of the chin, face, top and back with
  brass screws, left showing in a row.
- **One panel opens:** the base, held by 4 M4 screws into inserts. Everything inside reaches
  the board through plugs.
- **What holds what:** each side carries 5 screws into panel edges: 2 into the face (above
  and below the display dado), 1 into the top, 2 into the back. Nothing is screwed panel to
  panel: the face's bevelled foot stands on the chin's top, the top panel's front-bottom
  corner sits on the face's back and its front stands against the face's chamfered back-top
  corner, its back end on the back panel's top edge; no void anywhere. The chin and the back
  also stand on the base's 4 M4 screws. `check_fit.py` verifies every side screw lies entirely in its
  panel's wood.
- **What shows outside besides the wood:** the screen in its window, the knob, the rocker switch, the brass screws along both sides, the USB-C slot on
  the left, and on the back the terminals' window and the grommet.
- **Rounded edges:** 4 mm on every outer edge, 8 mm on the top-front edge and the base's top
  edges. The side screws (4 × 45) sit 1 mm past the middle of the panel edges, 10 mm in from
  the side's outline, so their heads clear the roundover. `out/clearances.md` lists every spacing.
- **Solid wood rules:** the grain runs as the cut list says (so every side screw enters
  long grain), every screw gets a pilot hole, and inserts go where a joint is undone again
  (the base, the ear feet) or where a screw would enter end grain (the ear plates).

The concept comes from Claude Design ("Doorstop v5 (wood cube)"). This folder is the
parametric model.

![front](out/view_front.png)

## Files

| File | What |
|---|---|
| `params.json` | **every size**. Change these, then run `./make.sh` |
| `geom.py` | the geometry derived from them (shared by the scripts below) |
| `build_cad.py` | builds the FreeCAD model (run by `make.sh` through `freecadcmd`) and checks that no part cuts into another |
| `templates.py` | drilling templates (SVG, print at 1:1) and the cut list |
| `check_fit.py` | measures every clearance and the screw spacing in the built model, writes `out/clearances.md` |
| `render.py` | preview pictures |
| `resave_gui.py` | the final save in the FreeCAD GUI (off-screen): everything visible but the speakers and the ears, both groups unfolded |
| `out/pytanyano_enclosure.FCStd` | the FreeCAD model: groups *Wood* (the parts to make) and *Reference* (the display, boards, pot, switch, adapter lead, speakers, to check the fit) |
| `out/pytanyano_enclosure.step` | the same for any other CAD program |
| `out/templates/*.svg` | one sheet per panel, seen from its outside face, with a 50 mm bar to check the print scale |
| `out/cutlist.md`, `.csv` | the parts, thicknesses, sizes and cuts |
| `out/clearances.md` | computed by `check_fit.py` on every build: the distance between each internal part and everything else, and the screw spacing |
| `out/view_*.png` | previews: front, back, left, exploded, from below with the base off, section |

`./make.sh` needs FreeCAD 1.x (`freecadcmd`, and `freecad` itself for a final off-screen save that
sets what is visible: without it FreeCAD opens every part hidden) and Python 3 with numpy and Pillow. It prints
`no overlaps` when no part cuts into another, and a `Result` line with the smallest clearance and screw spacing. Otherwise it names the two parts and the size of the
overlap.

## Cut list (current values)

See `out/cutlist.md`: every part is 18 mm; the base is 300 × 117. The only angled saw cut is
the face's foot (26.6°); the chin and the top are plain square boards. The face gets two
planed facets besides: its inner foot tip, flush with the chin's back, and its back-top corner,
vertical in the box, which the top panel's front stands against. The grain direction per part
is in the list.

## Measured (2026-10-20, from the ruler photos) and still to check

In `params.json`:

| Part | Measured |
|---|---|
| Display module | PCB 85 × 50 (TPM408-2.8, measured by hand with its carrier), held from inside by 4 wood screws 2.9 × 13 through its corner holes into the dado's floor (the face leans back, so it lies on that floor by itself; the header-side pair also passes through the carrier's corner holes); the glass 68 wide over the full height, about 7 mm from the SD end and 10 from the header end, so the PCB and its screws sit 1.5 mm off the face's centre towards the header end (`display_dx`) and the glass lands centred; the window is centred on the face and cut to the glass, 64 × 48, overlapping it 2 mm at the sides and 1 mm top and bottom, so the picture shows wherever it sits in the glass and the glass's dark border frames it; corner holes 4 mm, 79 × 44 apart (by hand); a 50 × 70 perfboard carrier soldered to the header 5 mm behind the PCB; the whole stack from the glass front to the wire ends 14.5 |
| Pot (volume) | a small module, PCB about 21 × 24, the pot's 12 × 10 × 7 body a little above its centre, 2 holes at the bottom corners, knurled 6 mm shaft 20 above the PCB (by hand), so 10 mm of it stands out of the chin |
| On/off switch | round rocker, bezel 23, body 20 with two spring clips at its sides, so a 20.5 mm hole; the clips need a panel of 3 mm and room to spring out, hence the 26 mm counterbore 15 deep from inside |
| ESP32-S3 DevKitC | 70 × 26 with the antenna, 14 tall from the pin tips to the top (by hand), no mounting holes of its own: it gets soldered onto a perfboard, and that is screwed to the base by 4 wood screws 2.9 × 13 (the pilots marked through the perfboard's holes on assembly; not in the model). In the model it stands on its 6 mm pins; both USB-C ports at one short end, about 7 and 18.5 from one long edge; only the USB port gets a slot (`usb_port_dy` 7 from the board's front edge: lay the board so that port is the front one) |
| Amp strip | 20 × 80 perfboard with two MAX98357; its wires leave its underside and hang about 30 mm below it (`amp_wire_hang`, the ruler photo), so it sits 32 mm up (`amp_board_z`), its ends on two cleats on the sides, their two 5.08 mm screw terminals (about 10 × 10, screws on top, wire holes to the back) along the back edge, about 37 and 61 mm from the strip's left end (`amp_block_x`, ±3 from the photo: check before cutting the window). The window is 10 mm taller than the blocks so a screwdriver reaches the screws from behind (`amp_screw_access`) |
| 5 V supply | one Alien CS-0520 5 V / 2 A wall adapter, its lead ending in two bare wires (`docs/wiring.md`, `hardware/harness`): + goes to the rocker switch in the chin, − to the amp strip's GND rail. A 6 mm grommet hole in the back (`power_inlet_*`) |
| Keyboard cable | a USB-B to USB-C cable: its USB-C plug fits the side slot. The other variant from `docs/wiring.md`, a USB-A cable plus an OTG adapter, does not: the adapter is too thick for the slot |
| Speakers | 140 × 50 × 25 by hand; external, not part of the build. The ears (`speaker_*`, `ear_*`) stay in the model as an optional add-on with placeholder sizes |

Still to measure directly:

| What | How |
|---|---|
| The pot's shaft | the module flat on the table, the ruler standing beside the shaft, camera at table level |
| Stock thickness | the planed boards: `side_t`, `chin_t`, `face_t`, `top_t`, `back_t`, `base_t`, `ear_t` |
| Keyboard strip | the strip behind the keys; the clamp lip should be 2 mm shorter: `lip` |

## Assembly (no glue)

1. Cut all parts square, with the grain as the cut list says. Bevel the face's foot at
   26.6°. Tape on the templates and drill every hole flat: window, slot, grommet hole, the
   shaft hole, the countersinks. Two dadoes right across the inside faces (router, or
   several saw kerfs and a chisel): the display's in the face, the amp strip's in the back;
   their open ends hide under the sides. Four 2 mm pilots in the display dado's floor. The notch in the left side's bottom edge the same
   way. Forstner bits from inside for the switch counterbore and the pot's pockets in the
   chin. Pilot every screw hole.
2. Fit the M4 inserts: 2 in the chin's bottom edge and 2 in the back's bottom edge, plus 4 in
   the base for the ear feet.
3. Dry-assemble on a flat board: screw the left side to the face, top and back edges
   (2.5 mm pilots), with the chin standing between the sides under the face's foot, then the
   right side. Check that it is square, plane the face's top flush
   with the top panel, then take the top off and plane the face's back-top corner down to the
   top's front line (the cut list gives the sizes), and sand the bottom flat.
4. Take it apart, round the edges (4 mm; 8 on the top-front edge and the base's top edges),
   sand (180 → 240), oil every part twice, and reassemble with brass screws.
5. Lay the display in its dado and fix it from inside (4 wood screws with washers through its corner holes), the pot module (2 small screws
   in its pocket) and the switch on the chin, and the knob on the shaft. Give each cable a
   plug and 10 cm of slack.
6. The ESP32, soldered onto its perfboard, goes at the front left, its port end in the left side's notch
   and its USB port behind the slot; mark the perfboard's holes on the base, drill 2 mm
   pilots and fix it with 4 wood screws. Screw a cleat to each side from inside, against the back (the side templates show
   them and the two pilots, 2.5 mm, 10 deep, from inside), a foam pad on each, and lay the amp strip on them with its back edge in the dado
   and its screw terminals behind the window; its wires hang below it. Pass the adapter's
   lead through the grommet and tie a knot inside. Feet underneath if you like.
7. The ESP32 on the base talks to three things in the shell: the display, the knob and the
   amp strip (I2S and its 5 V). Plug those in, lower the shell onto the base, and fit the
   4 M4 screws from below.
8. Ears: screw each plate onto its foot and push the speaker's grommet pins into the plate's
   two holes, then fit the foot to a base wing with 2 thumb screws. An ear can also stand
   alone.

**Service:** unplug the keyboard, undo the clamp and the 4 base screws, and lift the
shell off. The ears stay on the base.

**Speaker leads:** cut the TV's JST plugs off, strip 7 mm, twist (or fit ferrules) and clamp
the leads in the green terminals from outside. Each MAX98357 output is bridged, with no
ground side: never join two channels on one stereo 3.5 mm jack. A mono jack per speaker is
fine.
