# Enclosure: "Doorstop v5", a wooden cube

The case for the screen, board and amps. It is a 100 × 75 × 100 mm wooden box:
- the screen on a face leaning back 26.6°;
- the knob (right) and the on/off switch (left) on the vertical "chin" below it;
- the USB-C slot on the left side;
- the 5 V and speaker jacks on the back.

It sits on a base board with a clamp lip in front, and the two TV speakers stand on the
base's wings as "ears".

The design rules:
- **No glue:** the thin 5 mm sides are screwed into the edges of the thicker chin, face, top
  and back.
- **One panel opens:** the base, held by 4 M4 screws into inserts. Everything inside reaches
  the board through plugs.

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

See `out/cutlist.md`. In short:
- sides 5 mm;
- chin and back 12 mm;
- face and top 9 mm;
- base 12 mm (300 × 111);
- ear plates and feet 9 mm.

The only angled cut is the face's foot (26.6°).

## To measure before cutting (then update `params.json`)

| Part | Values | Now (assumed) |
|---|---|---|
| Display module | PCB `display_pcb_w/h/t`; glass size and **its offset on the PCB** (`display_glass_*`, the window is centred on it); the 4 corner holes' pitch `display_hole_pitch_x/y`; depth behind the PCB (pins, SD socket) `display_depth_behind` | 86 × 50 × 1.6; glass 69 × 50 × 2; holes 80 × 44; 12 behind |
| Pot (volume knob) | body diameter and depth `pot_body`, `pot_depth`; bushing diameter `knob_hole`; anti-rotation pin offset `knob_pin_dx`; the knob itself `knob_d`, `knob_h` | Ø17 × 15, M7 bushing, pin 7 mm off |
| On/off switch | mounting hole `switch_hole`; body (in `build_cad.py`: 13 × 8 × 13) | Ø6 |
| Jacks | hole per jack (`jacks`) | 5 V 8, speakers 6 |
| Board | perfboard `perfboard_w/d` and where it sits `perfboard_x0`; ESP32 board `esp_w/d/h`; where its **USB-C ports** are, to place the slot (`usb_slot_*`) | perfboard 70 × 50; ESP 69 × 26 × 14.4; slot 24 × 10, 16 from the front, 3 up |
| Speakers | `speaker_len/w/t` and the **grommet hole pitch** `speaker_grommet_pitch` | 165 × 48 × 38, 135 |
| Keyboard | the strip behind the keys (the clamp lip should be 2 mm shorter): `lip` | 36 |
| Wood | the real thickness of your boards (plywood is often 0.3–0.5 mm off nominal): `side_t`, `chin_t`, `face_t`, `top_t`, `back_t`, `base_t`, `ear_t` | 5 / 12 / 9 / 9 / 12 / 12 / 9 |

## Assembly (no glue)

1. Cut all parts square. Bevel the face's foot at 26.6°. Tape on the templates and drill
   every hole flat: window, slot, jacks, knob and switch with their counterbores (drilled
   from inside), and the countersinks.
2. Fit the M4 inserts: 2 in the chin's bottom edge and 2 in the back's bottom edge, plus 4 in
   the base for the ear feet.
3. Dry-assemble on a flat board: screw the left side to the chin, face, top and back edges
   (2 mm pilots), then the right side. Check that it is square, plane the face's top flush
   with the top panel and sand the bottom flat.
4. Take it apart, sand (180 → 240), ease the edges, oil every part twice, and reassemble.
5. Fit the display (4 screws through the face, with spacers), the pot, knob and switch on
   the chin, and the jacks on the back. Give each cable a plug and 10 cm of slack.
6. Put the perfboard on standoffs on the base, with the ESP32's USB-C ports right behind the
   left slot. Put cork under the lip and feet underneath.
7. Plug in the shell's 5 cables (display, knob, power, speaker L and R), lower the shell
   onto the base, and fit the 4 M4 screws from below.
8. Ears: screw each plate onto its foot and the speaker onto the plate by its grommets, then
   fit the foot to a base wing with 2 thumb screws. An ear can also stand alone.

**Service:** unplug the USB-C cables, undo the clamp and the 4 base screws, and lift the
shell off. The ears stay on the base.
