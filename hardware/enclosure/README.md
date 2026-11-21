# Enclosure: "Doorstop v5", a wooden cube

The case for the screen, board and amps. It is a 160 × 81 × 120 mm box in solid hardwood
(beech or oak), 18 mm everywhere, the thinnest board the shop sells:
- the screen (with its carrier perfboard) in a pocket in the inside of a face leaning back
  26.6°, so it sits 6 mm behind the surface;
- the knob (right) and the on/off switch (left) on the vertical "chin" below it;
- two floors inside: the ESP32 on the base (the board is a USB host with the OTG jumper
  closed and flashes over the air, so the UART port stays inside), and above it, on a bar
  between the sides against the back, the amp strip;
- on the back, nothing cut on the inside: two spring terminal plates for the speakers, a
  hole for the keyboard's OTG cable socket (the cable runs from the ESP32's port, loops in
  the channel along the right side and sits in the back with its socket flush), and a
  grommet hole for the 5 V adapter's lead.

It sits on a base board with a clamp lip in front. The two TV speakers are external; the
base's wings and the "ears" that would hold them are an optional add-on.

The design rules:
- **No glue:** the sides are screwed into the edges of the chin, face, top and back with
  brass screws, left showing in a row.
- **One panel opens:** the base, held by 4 M4 screws into inserts. Everything inside reaches
  the board through plugs.
- **What holds what:** each side carries 6 brass screws into panel edges, all 4 × 30, 12 mm in: 1
  into the chin (short of the switch counterbore and the pot pocket, so the chin
  stays put when the base is off), 2 into the face (above and below the display pocket), 1
  into the top, 2 into the back. The bar inside sits dry on 2 wooden dowels at each end, held
  between the sides. Nothing is screwed panel to
  panel: the top is one board over everything, its bevelled front continuing the slope; the
  face's top end tucks under it and its bevelled foot stands on the chin; the back stands
  under the top's back end. No void anywhere. The chin and the back also stand on the
  base's 4 M4 screws. `check_fit.py` verifies every side screw lies entirely in its
  panel's wood.
- **What shows outside besides the wood:** the screen in its window, the knob, the rocker switch, the brass screws along both sides, and on the back the two terminal plates with their spring clips, the OTG socket and the grommet.
- **Rounded edges, in the model only:** the model and the drawings carry 4 mm rounds on every
  outer edge and 8 mm on the top-front edge and the base's top edges, so the pictures show the
  finished look and nothing sits where a round would cut it. Rounding is not part of the build
  below: the box is made and used with square edges, and the rounds are a separate job for
  later, with its own tools. The side screws sit 1 mm past the middle of the panel edges, 10 mm
  in from the side's outline, so their heads stay clear of a round whenever it is made.
  `out/clearances.md` lists every spacing.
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
| `templates.py` | drilling templates (SVG, print at 1:1, with the notes) and the cut list |
| `glue_templates.py` | the glue-on templates, in two series: series 1 on the whole board before any cut, series 2 on the cut parts |
| `views.py` | the views sheet: the assembled case from several sides, opened up, and the boards with internal cuts alone, each seen from the face where the cuts are |
| `check_templates.py` | run by `make.sh` after the templates: every hole printed on both template series must exist in the built model at the same place, size, direction and depth; probes just inside and outside each printed cut-out; each part's printed size against the model |
| `check_fit.py` | measures every clearance and the screw spacing in the built model, writes `out/clearances.md` |
| `render.py` | preview pictures |
| `shopping.py` | the shopping checklist, one A4 double-sided: cutting sketches of the two board shapes that hold every part (a narrow strip 200 wide or a near square 400 wide), the boards for other jobs, every fastener counted from the model, the drill bits and the parts still to choose, with the names to ask for in the shop and 1:1 previews |
| `resave_gui.py` | the final save in the FreeCAD GUI (off-screen): everything visible but the speakers and the ears, both groups unfolded |
| `out/pytanyano_enclosure.FCStd` | the FreeCAD model: groups *Wood* (the parts to make) and *Reference* (the display, boards, pot, switch, adapter lead, speakers, to check the fit) |
| `out/pytanyano_enclosure.step` | the same for any other CAD program |
| `out/templates/*.svg` | one sheet per panel (and the bar), seen from its outside face, with a 50 mm bar to check the print scale |
| `out/templates_1_board.pdf`, `.html` | series 1, glued on the whole board (`board_len` × `board_w`, now 800 × 300): an overview at 1:5 with the order of work, then 3 landscape A4 sheets side by side tiling the used part at 1:1 (from the lower edge to just past the second strip), one blue grid every 50 mm (crosses labelled x/y) shared by all sheets, trim lines where they overlap. On it: every separating cut numbered in order as a red kerf band, beside each an orange dashed line where the jigsaw shoe's side edge runs (`jigsaw_shoe_side`, 35); every hole drilled from the board's top face; the face's window with its 4 corner holes, cut directions, and an orange bar where the shoe's front stops (`jigsaw_shoe_front`, 36); the face's pocket; the chin's pockets in their order |
| `out/face_layers.pdf`, `.html` | the face as two glued layers instead of one board with a chiselled pocket (`face_layers.py`): the FRONT layer (8, the glass's window, corner holes inside the corners) and the BACK layer (10, the display board's opening, corner holes centred on the corners so the board's square corners fit), each cut while oversize with the jigsaw's side lines and stop bars, glued on 2 pins, the blank cut out of the pair |
| `out/templates_2_parts.pdf`, `.html` | series 2, on the cut parts, 4 landscape A4 sheets: the two sides stacked (left on top, inside faces together, the back clamped across their back edges as a fence: holes and slope through both, the bottom-edge inserts), each side's inside face (the bar's dowel holes), the chin's front and bottom edge, the face's front with the top bevel and both long edges, the top's bevel, the bar's ends and the ear plates' bottom edges |
| `out/views.pdf`, `views/*.png` | the views sheet, 4 A4 pages |
| `out/cutlist.md`, `.csv` | the parts, thicknesses, sizes and cuts |
| `out/shopping.pdf`, `.html` | the shopping checklist, to print |
| `out/shopping_rest.pdf`, `.html` | what was still to buy after the first shop trip (2026-10-24): grommet, spacers, drill driver, sandpaper, water-based matte varnish, with substitutes if the shop has no exact size |
| `out/shopping_next.pdf`, `.html` | the third trip (2026-10-30), Montenegrin only: wax brushes, clamps, the bits not yet bought (1, 4, 5 and the new model's 3, 7, 7.5, Forstner 32), heat shrink |
| `out/clearances.md` | computed by `check_fit.py` on every build: the distance between each internal part and everything else, and the screw spacing |
| `out/view_*.png` | previews: front, back, left, exploded, from below with the base off, section |

`./make.sh` needs FreeCAD 1.x (`freecadcmd`, and `freecad` itself for a final off-screen save that
sets what is visible: without it FreeCAD opens every part hidden) and Python 3 with numpy and Pillow. It prints
`no overlaps` when no part cuts into another, and a `Result` line with the smallest clearance and screw spacing. Otherwise it names the two parts and the size of the
overlap.

## Cut list (current values)

See `out/cutlist.md`: every part is 18 mm; the base is 300 × 117. Three bevel cuts, all at the
one 26.6° setting: both ends of the face (a parallelogram) and the top's front edge, which
continues the face's slope. The chin, the back and the bar are plain square boards. The face's
inner foot tip stays as cut, 2 mm past the chin's back inside the box. The grain direction per part is in the
list. The 12 parts come off an 800 × 300 board (half of the bought 800 × 600) in two strips, leaving a whole 800 × 114.

## Layout (2026-10-30)

Two floors, no cuts in the side walls and nothing cut on the back's inside:
- **First floor, the base:** the ESP32 on its perfboard, along the back wall and 1 mm in front of
  it, 10 mm from the left side, its USB-C ports at its right end (so the pin row with the
  soldered wires is at its front, towards the display and the chin). The keyboard's OTG
  cable (USB-C plug, 15 cm, USB socket at the other end) plugs in there, its straight plug
  needs 25 mm and a bend, so it loops in the 17 mm channel along the right side and rises
  to its socket housing, which sits in a 15 × 9 hole through the back at the bottom right,
  flush with the outside. The adapter's lead comes through the grommet at the bottom left,
  beside the ESP32's antenna end, and runs along the left wall to the switch.
- **Second floor, the bar:** 124 × 26 × 18 between the sides against the back, 20 to 38 up, on
  2 wooden dowels 6 × 30 at each end, dry: 10 deep in the side's inside face (8 mm of wood stays),
  21 in the bar's end grain; two, so it cannot turn, and the sides, screwed to the panels, hold
  it. No screws, no inserts. The amp strip lies on it on two 7 mm
  spacers (its wire loops under it), components up, held by two 2.9 × 19 screws; its two
  screw terminals hang past its front edge, screws up. It is wired before the bar goes in,
  and the bar comes out with the right side off (its 6 screws): the service route for the amps.
- **The back:** two vertical spring terminal plates at ±14 from the middle, their tab holes above
  the bar so the speaker wires come through into free air and down to the amp terminals
  over the bar's top; the wires are soldered to the plates' tabs first, fed through the 7 mm
  holes, and the plate screwed on with two 2.9 × 9.5. The clip bodies stand 23 mm proud of
  the back.
- **The chin:** the pot is panel-mounted by its own nut: a pocket from inside, 14 deep, cut with
  the 20 mm hole saw on the shaft (the round board and the can) and a notch chiselled out
  towards the pins (19 from the shaft, 17 tall: the tab and the pins), or one 32 mm Forstner
  hole 3 right of the shaft if you have one; it leaves a 4 mm wall, which its M7 bushing
  passes (7.5 hole); the washer and one nut on the front, the knob over them with 1.5 mm to
  spare. A 3 mm hole in the pocket's floor takes its anti-rotation lug (its position is a
  guess in `params.json`, `pot_lug_dz`: check it against the part, or snap the lug off).

## Measured and still to check

In `params.json`:

| Part | Measured |
|---|---|
| Display module | PCB 85 × 50 (TPM408-2.8, measured by hand with its carrier), held from inside by 4 wood screws 2.9 × 9.5 through its corner holes, on 2 mm spacers (the glass stands 2 mm proud of the PCB and the holes lie outside it), into the pocket's floor, which is 8 mm thick (the pocket 10 deep; the carrier then stands 0.2 mm proud of the face's back, in free air) (the face leans back, so it lies on that floor by itself; the header-side pair also passes through the carrier's corner holes); the glass 68 wide over the full height, about 7 mm from the SD end and 10 from the header end, so the PCB and its screws sit 1.5 mm off the face's centre towards the header end (`display_dx`) and the glass lands centred; the window is centred on the face and cut to the glass, 64 × 48, overlapping it 2 mm at the sides and 1 mm top and bottom, so the picture shows wherever it sits in the glass and the glass's dark border frames it; corner holes 4 mm, 79 × 44 apart (by hand); a 50 × 70 perfboard carrier soldered to the header 5 mm behind the PCB; the whole stack from the glass front to the wire ends 14.5 |
| Pot (volume), 2026-10-30 | a pot on a small brown board (no mounting holes): round under the can, about 17 across (`pot_pcb_d`, from the photo), with a tab 15 tall (`pot_pcb_h`) carrying the 3 pins, its edge 12 from the shaft; can ø12, 8 deep behind the board; M7 bushing 7.5 long with two 2 mm nuts and a washer, knurled 6 mm shaft; an anti-rotation lug 2 to 3 mm tall beside the bushing; the knob ø13 × 16, its tip 24 from the board (by hand) |
| On/off switch | round rocker, bezel 23, body 20 with two spring clips at its sides, so a 20.5 mm hole; the clips need a panel of 3 mm and room to spring out, hence the 26 mm counterbore 15 deep from inside |
| ESP32-S3 DevKitC | 70 × 26 with the antenna, 14 tall from the pin tips to the top (by hand), no mounting holes of its own: it gets soldered onto a perfboard cut down to 57 × 31 (`esp_board_*`, in the model): the ESP32's outline plus one row of holes along each pin row, the port end overhanging it by 14.5 so a plug can mate. It is screwed to the base by 4 wood screws 2.9 × 9.5 into 2 mm pilots, one at each corner in the row outside the pins. It lies along the back wall, the board 1 mm in front of it and 10.5 mm from the left side, ports to the right (`esp_port_end`): the port face is 42 mm from the right side, room for the OTG plug (25) and the cable's bend. Soldered through a perfboard the ESP32 sits lower than on its pin tips: the PCB 4.1 up (perfboard 1.6 + header plastic 2.5), the module top 12.1; both USB-C ports at one short end, about 7.5 and 18.5 from one long edge. The USB (OTG) port is the one beside the 5V/GND end of the pin row that carries the soldered wires; with the ports at the right end and the components up that row lies at the front, so the OTG port is 7.5 from the ESP32's front edge (`usb_port_dy`), the UART port 18.5 (`uart_port_dy`) |
| Amp strip | 20 × 80 perfboard with two MAX98357; its wires leave its underside and hang below it (30 mm loose in the ruler photo; tied up to 6, `amp_wire_hang`, in the 7 mm spacer gap on the bar), its two 3.5 mm screw terminals (8 wide, 8 deep, their top 13 above the strip's underside, screws on top) on the amp boards past the strip's edge, at 42–50 and 63–70 from one end (`amp_block_x`, from the marked ruler photo of 2026-10-21). On the bar it lies components up with the terminals towards the FRONT, 1 mm in front of the back panel; the terminal blocks' top is 2.4 mm behind the display carrier |
| 5 V supply | one Alien CS-0520 5 V / 2 A wall adapter, its lead ending in two bare wires (`docs/wiring.md`, `hardware/harness`): + goes to the rocker switch in the chin, − to the amp strip's GND rail. A 6 mm grommet hole in the back (`power_inlet_*`) |
| Keyboard cable | a straight USB-C male to USB female OTG cable, 15 cm (in hand, 2026-10-30): its plug at the ESP32's port (`otg_plug`, body 25 × 12 × 8 assumed like the old adapter's), its socket housing (`otg_socket`, 14 × 8 × 25 assumed) through the back's 15 × 9 hole (`otg_hole_*`), flush with the outside, 10 mm above the plug so the cable has room to loop. **Measure the housing and the plug body and correct these before the back is drilled** |
| Speaker terminal plates (2026-10-30) | rectangular spring plates 51 × 21 × 3, the 28 × 14 clip body standing 20 proud on the front, behind the plate only two 7 to 8 mm solder tabs 17 apart; 3 mm mounting holes 42 apart. On the back's outside, vertical, at ±14 (`plate_*`) |
| Speakers | 140 × 50 × 25 by hand; external, not part of the build. The ears (`speaker_*`, `ear_*`) stay in the model as an optional add-on with placeholder sizes; the plate stands beside the box |

Still to measure directly:

| What | How |
|---|---|
| The OTG cable's ends | the socket housing's width, thickness and length; the plug body's length (`otg_socket`, `otg_plug`) |
| The pot's lug | its distance from the shaft axis and which way it points (`pot_lug_dx`, `pot_lug_dz`), or snap it off |
| Stock thickness | the planed boards: `side_t`, `chin_t`, `face_t`, `top_t`, `back_t`, `base_t`, `ear_t`, `bar_t` |
| Keyboard strip | the strip behind the keys; the clamp lip should be 2 mm shorter: `lip` |

## Hardware

| What | Size | Count |
|---|---|---|
One size of each kind, so the shopping list (`out/shopping.pdf`) is short: a brass wood screw for the box, a machine screw and an insert for everything that comes apart, a pan head screw for the electronics and a longer one of the same family for the amp strip on its spacers.

| What | Size | Count |
|---|---|---|
| Side screws, brass, countersunk: 10 into the face, top and back edges, 2 into the chin's ends, all 12 mm in | 4 × 30 | 12 (drive a steel 4 × 30 first in every hole: brass twists off in hardwood) |
| Machine screws M4, pan head (DIN 7985), each sunk in a 90° countersink 9.5 wide, 4 deep, cut with the combination countersink: 4 hold the base, into the chin's and the sides' inserts (the sides' 39 from the front); the ears take 4 down through the feet into the base wings and 4 up through the feet into the plates | M4 × 25 | 4 (+ 8 for the ears) |
| Threaded inserts M4, nylon (6 mm hole, 13 deep, so the screw never bottoms out in the countersunk holes; 10 long): 2 in the chin's bottom edge, 1 in each side's; the ears: 4 in the base wings, 2 in each plate's bottom edge | M4 × 10 | 4 (+ 8 for the ears) |
| Wooden dowels, fluted, dry: the bar, 2 at each end (holes 6 mm: 10 deep in the sides from inside, 21 in the bar's ends) | 6 × 30 | 4 |
| Pan head self-tapping screws (DIN 7981): 4 display, 4 ESP32 perfboard, 4 the two terminal plates; 2 mm pilots | 2.9 × 9.5 | 12 (the display's on 2 mm spacers: 2 M3 washers 1 mm each; the ESP32's perfboard cut down to 57 × 31 around the module, one row of holes outside each pin row, its 4 corner holes drilled out to 3 mm where the base template puts the pilots) |
| Pan head self-tapping screws, the amp strip onto the bar through its spacers; 2.5 mm pilots 10 deep | 2.9 × 19 | 2 |
| Nylon spacers, 3 mm bore, under the amp strip (or M3 nuts and washers stacked) | 6 × 7 | 2 |
| Washers M3, 1 mm | M3 | 8 |
| Grommet | 6 mm hole | 1 |
| The pot's own washer and one of its nuts (M7) | | from the pot |

## Assembly (no glue)

1. Cut all parts square, with the grain as the cut list says. Bevel both ends of the face
   and the top's front edge at 26.6°, one saw setting; the face is a parallelogram, so cut
   its second end after turning the board round in its own plane, not after flipping it over
   (flipped, you get a trapezoid). Glue series 1 (`out/templates_1_board.pdf`, printed at
   100 %, the 100 mm bar checked) on the whole board and do everything on it before the first
   saw cut, then the cuts in their numbered order; then series 2 (`out/templates_2_parts.pdf`)
   on the parts. In short: drill every hole flat: window, grommet
   hole, the bushing hole, the back's holes, the countersinks (the base's and the ear feet's 9.5 mm ones from
   below, centred on the through holes). The face's window first: a 10 mm hole in each (room for the jigsaw's blade)
   corner, then the jigsaw from hole to hole (the corners stay round, the glass's dark border
   hides them). Then the display's pocket in the inside, 86 × 51 and 10 deep, stopped short of
   the edges: with the window out, only a rim is left, two strips about 11 wide at the sides
   and 1.5 mm ledges above and below; saw kerfs to a pencilled depth line on the window's
   edges, then the chisels (10 mm for the strips). Four 2 mm pilots in the pocket's
   floor, 4 deep, tape on the bit (the floor is 8). Handle the face gently until it is
   between the sides: beside the window it is only 8 thick. In the chin, the switch pocket comes first, from inside, the
   chin clamped flat on a backing board: the 20 mm hole saw 15 deep, not through (its pilot
   drill goes through), break the plug out, then from the front the hole saw, guided by the
   pilot hole, cuts the 20 hole, filed out to 20.5, and the pocket is chiselled out to 26
   (the floor stays 3). The pot's pocket from inside: the 3 mm lug hole first, 17 deep, then
   the 20 mm hole saw on the shaft, 14 deep (its pilot goes through where the bushing hole
   comes), the plug broken out, the notch for the tab and pins chiselled to the same depth
   (the wall left is 4); then the 7.5 bushing hole from the front. The back: the 7 mm
   tab holes and the 6 mm grommet hole through, the 15 × 9 socket hole (drill 9 at both
   ends, saw or file the rest), the plates' 2 mm pilots 8 deep from outside. The bar: 2 pilots
   2.5 mm, 10 deep, in its top. Pilot every screw hole.
2. Fit the M4 inserts (6 mm holes, 13 deep): 2 in the chin's bottom edge and 1 in each side's
   bottom edge, plus 4 in the base for the ear feet. The bar's dowel holes: 2 in each side's
   inside face, 6 mm, 10 deep (series 2, after unstacking), and 2 in each end of the bar, 21 deep.
3. Dry-assemble on a flat board: screw the left side to the chin, face, top and back edges
   (2.5 mm pilots, steel screws), then the right side. Check that it is square, that the
   top's bevel runs on from the face's slope without a step, and sand the bottom flat.
4. Take it apart, break the sharp edges with a pass of 180 paper, sand (180 → 240), oil
   every part twice. (The rounded edges in the model are left for later, see the design rules.)
5. Fit the pot in the chin: its pin board's face against the pocket's floor, the lug in its
   hole, the washer and one nut on the front; the knob on the shaft (its back face clears the
   nut by 1.5 mm). The switch snaps into its hole. Reassemble with brass screws, but only the
   LEFT side for now, to the chin, face and top; the back and the right side stay off.
6. Through the open back, lay the display in its pocket on its 4 spacers (2 washers each) and drive its 4 screws
   from inside (the screwdriver stands square to the face, which is only possible while the
   back is off: with it on, the driver hits the back panel 32 mm behind the top screws).
   Solder the speaker wires to the two plates' tabs, feed them through the back's tab holes
   and screw the plates on from outside. Push the OTG cable's socket housing into its hole
   from inside, flush with the outside, and fix it (hot glue). Then fit the back panel to the
   left side with its 2 screws. Give each cable a plug and 10 cm of slack.
7. The amp strip onto the bar: its 2 screws through the strip and the spacers into the bar's
   pilots, terminals to the front, screws up, wire loops tied up under it; clamp the speaker
   wires from the plates into its terminals and plug its I2S and 5 V lead in. Push 2 dowels
   into the left side's holes, set the bar on them against the back, 2 dowels into its other
   end, and bring the right side on: onto those dowels, then its 6 brass screws into the chin,
   face, top and back. Pass the adapter's lead through the grommet and tie a knot inside.
8. The ESP32 on its perfboard goes on the base template's 4 pilots, ports to the right (all 4
   screws go in now, with the shell off), the OTG plug in its USB port. It talks to three
   things in the shell: the display, the knob and the amp strip (I2S and its 5 V). Plug those
   in, lay the cable's loop along the right wall, and lower the shell onto the base; nothing
   in the shell touches the board. Fit the 4 M4 screws from below.
9. Ears: screw each plate onto its foot from below (2 M4 up through the foot's back edge into
   the plate's inserts) and push the speaker's grommet pins into the plate's two holes, then
   fit the foot to a base wing with 2 M4 screws from above; both sit in front of the plate.
   An ear can also stand alone.

**Service:** unplug the keyboard, undo the clamp and the 4 base screws, and lift the
shell off; for the amps, the right side's 6 screws too, and the bar lifts off its dowels. The ears stay on the base.

**Speaker leads:** cut the TV's JST plugs off, strip 7 mm, and clip the leads into the
plates' spring terminals from outside. Each MAX98357 output is bridged, with no
ground side: never join two channels on one stereo 3.5 mm jack. A mono jack per speaker is
fine.
