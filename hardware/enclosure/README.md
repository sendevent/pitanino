# Enclosure: "Doorstop v5", a wooden cube

The case for the screen, board and amps. It is a 114 × 75 × 100 mm box in solid hardwood
(beech or oak), 12 mm everywhere:
- the screen (with its carrier perfboard) on a face leaning back 26.6°;
- the knob (right) and the on/off switch (left) on the vertical "chin" below it;
- the USB-C slot on the left side;
- the 5 V and speaker jacks on the back.

It sits on a base board with a clamp lip in front, and the two TV speakers stand on the
base's wings as "ears".

The design rules:
- **No glue:** the sides are screwed into the edges of the chin, face, top and back with
  brass screws, left showing in a row.
- **One panel opens:** the base, held by 4 M4 screws into inserts. Everything inside reaches
  the board through plugs.
- **Rounded edges:** 4 mm on every outer edge, 8 mm on the top-front edge and the base's top
  edges. The side screws sit 1 mm past the middle of the panel edges so their heads clear
  the roundover.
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
| `render.py` | preview pictures |
| `out/pytanyano_enclosure.FCStd` | the FreeCAD model: groups *Wood* (the parts to make) and *Reference* (the display, board, pot, switch, jacks, speakers, to check the fit) |
| `out/pytanyano_enclosure.step` | the same for any other CAD program |
| `out/templates/*.svg` | one sheet per panel, seen from its outside face, with a 50 mm bar to check the print scale |
| `out/cutlist.md`, `.csv` | the parts, thicknesses, sizes and cuts |
| `out/view_*.png` | previews: front, back, left, exploded, from below with the base off, section |

`./make.sh` needs FreeCAD 1.x (`freecadcmd`) and Python 3 with numpy and Pillow. It prints
`no overlaps` when every part fits. Otherwise it names the two parts and the size of the
overlap.

## Cut list (current values)

See `out/cutlist.md`: every part is 12 mm; the base is 300 × 111. The only angled cut is
the face's foot (26.6°). The grain direction per part is in the list.

## Measured (2026-10-20) and still to check

Measured on the real parts, now in `params.json`:

| Part | Measured |
|---|---|
| Display module | PCB 86 × 50; glass about 69 wide, sitting about 7 mm from the SD end and 10 mm from the header end (`display_pcb_dx` 1.5); a 50 × 70 perfboard carrier soldered to the header about 8 mm behind the PCB; the whole stack from the glass front to the wire ends about 18 mm |
| Pot (volume) | a small module, PCB about 21 × 24 with a 9 mm pot (no threaded bushing), 2 corner holes, knurled 6 mm shaft standing about 18 above the PCB |
| On/off switch | round rocker, bezel 23, so a 20.5 mm hole; its snap-in clips need a panel of 3 mm, hence the 24 mm counterbore 9 deep from inside |
| ESP32-S3 DevKitC | 69 × 26, loose (no main board), both USB-C ports at one short end |
| Amp board | 20 × 80 perfboard with two MAX98357 and two screw terminals, about 13.6 high |
| Speakers | 165 long; grommet pins 140 apart on a 42 mm side; the body is 51 at the back and 34 at the front |

Still assumed (check before cutting the chin and the back):

| What | Assumed | How to check |
|---|---|---|
| The pot's shaft | 18 mm from the PCB's surface to its tip (`pot_shaft`, read off a photo, ±1); the module stands in a 2 mm pocket with the pot body in a 7.5 mm pocket, 4.5 mm of wood left, and 8 mm of shaft shows for the knob | if the knob needs more shaft, deepen `pot_pcb_pocket_depth` (each mm of pocket is a mm more shaft outside) |
| The knob | Ø20 × 15 | whatever knob you fit; the hole does not change |
| The display's hole pitch | 80 × 44 | lay the display on the face template before drilling |
| Jacks on the back | 5 V Ø8, speaker leads Ø6 | if the speaker leads simply pass through, the holes stay; a 4-pin plug needs about Ø12 |
| Stock thickness | 12 everywhere | measure the planed boards: `side_t`, `chin_t`, `face_t`, `top_t`, `back_t`, `base_t`, `ear_t` |
| Keyboard strip | 36 | the strip behind the keys; the clamp lip should be 2 mm shorter: `lip` |

## Assembly (no glue)

1. Cut all parts square, with the grain as the cut list says. Bevel the face's foot at
   26.6°. Tape on the templates and drill every hole flat: window, slot, jacks, the shaft
   hole and the pot pockets, the switch with its counterbore (from inside), and the
   countersinks. Pilot every screw hole.
2. Fit the M4 inserts: 2 in the chin's bottom edge and 2 in the back's bottom edge, plus 4 in
   the base for the ear feet.
3. Dry-assemble on a flat board: screw the left side to the chin, face, top and back edges
   (2 mm pilots), then the right side. Check that it is square, plane the face's top flush
   with the top panel and sand the bottom flat.
4. Take it apart, round the edges (4 mm; 8 on the top-front edge and the base's top edges),
   sand (180 → 240), oil every part twice, and reassemble with brass screws.
5. Fit the display (4 screws through the face, with spacers), the pot module (2 small screws
   in its pocket) and the switch on the chin, the knob on the shaft, and the jacks on the back. Give each cable a plug and 10 cm of slack.
6. Stick the ESP32 to the base on foam tape at the back left, its USB-C ports right behind the
   left slot, and the amp board flat at the front right (the base template shows both; a
   small cleat on each side keeps them from sliding). Put cork under the lip and feet
   underneath.
7. Plug in the shell's 5 cables (display, knob, power, speaker L and R), lower the shell
   onto the base, and fit the 4 M4 screws from below.
8. Ears: screw each plate onto its foot and push the speaker's grommet pins into the plate's
   two holes, then fit the foot to a base wing with 2 thumb screws. An ear can also stand
   alone.

**Service:** unplug the USB-C cables, undo the clamp and the 4 base screws, and lift the
shell off. The ears stay on the base.
