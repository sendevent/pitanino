# Enclosure: "Doorstop v5", a wooden cube

The case for the screen, board and amps. It is a 126 × 81 × 100 mm box in solid hardwood
(beech or oak), 18 mm everywhere, the thinnest board the shop sells:
- the screen (with its carrier perfboard) in a dado across the inside of a face leaning back
  26.6°, so it sits 6 mm behind the surface;
- the knob (right) and the on/off switch (left) on the vertical "chin" below it;
- a slot on the left side for the ESP32's USB port (the keyboard; the board is a USB host
  with the OTG jumper closed and flashes over the air, so the UART port stays inside). The
  board lies against the back panel and its port end sits in a notch inside that wall, so
  the plug passes only 3 mm of wood and the keyboard cable leaves behind a speaker standing
  beside the box;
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
- **What holds what:** each side carries 6 screws into panel edges, all 4 × 30, 12 mm in: 1
  into the chin (short of the switch counterbore and the pot pocket, so the chin
  stays put when the base is off), 2 into the face (above and below the display dado), 1
  into the top, 2 into the back. Nothing is screwed panel to
  panel: the top is one board over everything, its bevelled front continuing the slope; the
  face's top end tucks under it and its bevelled foot stands on the chin; the back stands
  under the top's back end. No void anywhere. The chin and the back also stand on the
  base's 4 M4 screws. `check_fit.py` verifies every side screw lies entirely in its
  panel's wood.
- **What shows outside besides the wood:** the screen in its window, the knob, the rocker switch, the brass screws along both sides, the USB-C slot on
  the left near the back, and on the back the terminals' window and the grommet.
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
| `glue_templates.py` | the glue-on cutting templates: every board at 1:1 on A4 pages, on the face where its work is done, with its bottom-edge strip where it takes inserts |
| `views.py` | the views sheet: the assembled case from several sides, opened up, and the boards with internal cuts alone, each seen from the face where the cuts are |
| `check_fit.py` | measures every clearance and the screw spacing in the built model, writes `out/clearances.md` |
| `render.py` | preview pictures |
| `shopping.py` | the shopping checklist, one A4 double-sided: cutting sketches of the two board shapes that hold every part (a narrow strip 200 wide or a near square 400 wide), the boards for other jobs, every fastener counted from the model, the drill bits and the parts still to choose, with the names to ask for in the shop and 1:1 previews |
| `resave_gui.py` | the final save in the FreeCAD GUI (off-screen): everything visible but the speakers and the ears, both groups unfolded |
| `out/pytanyano_enclosure.FCStd` | the FreeCAD model: groups *Wood* (the parts to make) and *Reference* (the display, boards, pot, switch, adapter lead, speakers, to check the fit) |
| `out/pytanyano_enclosure.step` | the same for any other CAD program |
| `out/templates/*.svg` | one sheet per panel, seen from its outside face, with a 50 mm bar to check the print scale |
| `out/cutting_templates.pdf`, `.html` | the glue-on templates: a cutting plan for the bought board (two strips off the factory edge, parts stacked where two fit across, numbered cuts, glue positions) and 9 A4 pages at 1:1 (the base on two sheets with a join line), each with a 100 mm bar and blue datum lines shared by every view and edge strip of a board |
| `out/face_edges.pdf`, `.html` | the face's two long edges at 1:1: bevels, planed foot tip, the display dado 10 deep, guides C and D |
| `out/views.pdf`, `views/*.png` | the views sheet, 4 A4 pages |
| `out/cutlist.md`, `.csv` | the parts, thicknesses, sizes and cuts |
| `out/shopping.pdf`, `.html` | the shopping checklist, to print |
| `out/shopping_rest.pdf`, `.html` | what is still to buy after the first shop trip (2026-10-24): grommet, foam pads, drill driver, sandpaper, water-based matte varnish, with substitutes if the shop has no exact size |
| `out/clearances.md` | computed by `check_fit.py` on every build: the distance between each internal part and everything else, and the screw spacing |
| `out/view_*.png` | previews: front, back, left, exploded, from below with the base off, section |

`./make.sh` needs FreeCAD 1.x (`freecadcmd`, and `freecad` itself for a final off-screen save that
sets what is visible: without it FreeCAD opens every part hidden) and Python 3 with numpy and Pillow. It prints
`no overlaps` when no part cuts into another, and a `Result` line with the smallest clearance and screw spacing. Otherwise it names the two parts and the size of the
overlap.

## Cut list (current values)

See `out/cutlist.md`: every part is 18 mm; the base is 300 × 117. Three bevel cuts, all at the
one 26.6° setting: both ends of the face (a parallelogram) and the top's front edge, which
continues the face's slope. The chin and the back are plain square boards. One planed facet:
the face's inner foot tip, flush with the chin's back. The grain direction per part is in the
list.

## Measured (2026-10-20, from the ruler photos) and still to check

In `params.json`:

| Part | Measured |
|---|---|
| Display module | PCB 85 × 50 (TPM408-2.8, measured by hand with its carrier), held from inside by 4 wood screws 2.9 × 9.5 through its corner holes, on 2 mm spacers (the glass stands 2 mm proud of the PCB and the holes lie outside it), into the dado's floor, which is 8 mm thick (the dado 10 deep; the carrier then stands 0.2 mm proud of the face's back, in free air) (the face leans back, so it lies on that floor by itself; the header-side pair also passes through the carrier's corner holes); the glass 68 wide over the full height, about 7 mm from the SD end and 10 from the header end, so the PCB and its screws sit 1.5 mm off the face's centre towards the header end (`display_dx`) and the glass lands centred; the window is centred on the face and cut to the glass, 64 × 48, overlapping it 2 mm at the sides and 1 mm top and bottom, so the picture shows wherever it sits in the glass and the glass's dark border frames it; corner holes 4 mm, 79 × 44 apart (by hand); a 50 × 70 perfboard carrier soldered to the header 5 mm behind the PCB; the whole stack from the glass front to the wire ends 14.5 |
| Pot (volume) | a small module, PCB about 21 × 24, the pot's 12 × 10 × 7 body a little above its centre, 2 holes at the bottom corners, knurled 6 mm shaft 20 above the PCB (by hand), so 10 mm of it stands out of the chin |
| On/off switch | round rocker, bezel 23, body 20 with two spring clips at its sides, so a 20.5 mm hole; the clips need a panel of 3 mm and room to spring out, hence the 26 mm counterbore 15 deep from inside |
| ESP32-S3 DevKitC | 70 × 26 with the antenna, 14 tall from the pin tips to the top (by hand), no mounting holes of its own: it gets soldered onto a perfboard cut down to 57 × 31 (`esp_board_*`, in the model): the ESP32's outline plus one row of holes along each pin row, ending 1 mm short of the left side so it stays out of the notch. It is screwed to the base by 4 wood screws 2.9 × 9.5 into 2 mm pilots, one at each corner in the row outside the pins. The ESP32 lies at the back left, its back end 8.5 mm into a pocket from the back's inside bottom edge, 12 deep (`esp_back_pocket_depth`, 6 mm of wood left), which also takes the perfboard's rear edge and its two rear screw heads; so its USB port is 64 from the front and its slot behind the speaker. Its port end sits in the left side's notch, 15 deep (`esp_pocket_depth`), so the port's face is 3 mm inside the side's outer face and a cable plug is easy to grip. The left cleat passes 1.9 above it (`cleat_h` 13) and the amp strip's wire loops are tied up to clear it (`amp_wire_hang` 18). Soldered through a perfboard the ESP32 sits lower than on its pin tips: the PCB 4.1 up (perfboard 1.6 + header plastic 2.5), the module top 12.1; both USB-C ports at one short end, about 7 and 18.5 from one long edge; only the USB (OTG) port gets a slot. It is the one beside the 5V/GND end of the pin row that carries the soldered wires, and with the ports at the left end and the components up that row lies at the back, so the port is 18.5 from the ESP32's front edge (`usb_port_dy`), 7.5 from its back edge; the UART port, 7 from the front edge, stays inside |
| Amp strip | 20 × 80 perfboard with two MAX98357; its wires leave its underside and hang below it (30 mm loose in the ruler photo; tie them up to 18, `amp_wire_hang`: the ESP32 lies under them, its top 12.1 up), so it sits 32 mm up (`amp_board_z`), its ends on two cleats on the sides, their two 3.5 mm screw terminals (8 wide, 8 deep, their top 13 above the strip's underside, screws on top, wire holes to the back) on the amp boards past the strip's back edge, at 42–50 and 63–70 from the strip's left end (`amp_block_x`, from the marked ruler photo of 2026-10-21, the strip laid components up with the terminals to the back). They stand about 4 mm proud of the back's outer face, and the window is 10 mm taller than them (`amp_screw_access`), so their screws are reached from above and behind |
| 5 V supply | one Alien CS-0520 5 V / 2 A wall adapter, its lead ending in two bare wires (`docs/wiring.md`, `hardware/harness`): + goes to the rocker switch in the chin, − to the amp strip's GND rail. A 6 mm grommet hole in the back (`power_inlet_*`) |
| Keyboard cable | either way through the side slot, 16 wide and 13 tall, 56 to 72 from the front, open to the side's bottom edge (`usb_slot_margin`, `usb_slot_h`): the USB-C to USB-A adapter in use (`usb_adapter`, measured 2026-10-21: tip 7, collar 2, body 25 x 14 x 8, in the model as USB_adapter) sits in the slot with 1 mm each side and 1.65 above, and stands 23.5 mm proud of the side with the Keystation's USB-A cable plugged into it; or a USB-B to USB-C cable's plug, whose body (12-14 wide, 6.5-7 thick) passes the same slot |
| Speakers | 140 × 50 × 25 by hand; external, not part of the build. The ears (`speaker_*`, `ear_*`) stay in the model as an optional add-on with placeholder sizes; the plate ends 9 mm in front of the USB slot, so the speaker on it hides the cable |

Still to measure directly:

| What | How |
|---|---|
| The pot's shaft | the module flat on the table, the ruler standing beside the shaft, camera at table level |
| Stock thickness | the planed boards: `side_t`, `chin_t`, `face_t`, `top_t`, `back_t`, `base_t`, `ear_t` |
| Keyboard strip | the strip behind the keys; the clamp lip should be 2 mm shorter: `lip` |

## Hardware

| What | Size | Count |
|---|---|---|
One size of each kind, so the shopping list (`out/shopping.pdf`) is short: a brass wood screw for the box, a machine screw and an insert for everything that comes apart, a pan head screw for the electronics and a longer one of the same family for the cleats.

| What | Size | Count |
|---|---|---|
| Side screws, brass, countersunk: 10 into the face, top and back edges, 2 into the chin's ends, all 12 mm in | 4 × 30 | 12 (drive a steel 4 × 30 first in every hole: brass twists off in hardwood) |
| Machine screws M4, pan head (DIN 7985), each sunk in a 90° countersink 9.5 wide, 4 deep, cut with the combination countersink: 4 hold the base, into the chin's and the sides' inserts (the back's bottom edge is taken by the ESP32's pocket; the sides' sit 39 from the front, 2.5 mm in front of the notch); the ears take 4 down through the feet into the base wings and 4 up through the feet into the plates | M4 × 25 | 4 (+ 8 for the ears) |
| Threaded inserts M4, nylon (6 mm hole, 13 deep, so the screw never bottoms out in the countersunk holes; 10 long): 2 in the chin's bottom edge, 1 in each side's; the ears: 4 in the base wings, 2 in each plate's bottom edge | M4 × 10 | 4 (+ 8 for the ears) |
| Pan head self-tapping screws (DIN 7981): 4 display, 4 ESP32 perfboard, 2 pot module; 2 mm pilots | 2.9 × 9.5 | 10 (the display's on 2 mm spacers: 2 M3 washers 1 mm each; the ESP32's perfboard cut down to 57 × 31 around the module, one row of holes outside each pin row, its 4 corner holes drilled out to 3 mm where the base template puts the pilots; the pot's stop 2 mm short of the chin's front) |
| Pan head self-tapping screws, the cleats; 2.5 mm pilots 10 deep | 2.9 × 19 | 4 |
| Washers M3, 1 mm | M3 | 8 |
| Grommet | 6 mm hole | 1 |
| Foam pads, self-adhesive, on the cleats | about 15 × 10, 2 to 3 mm | 2 |

## Assembly (no glue)

1. Cut all parts square, with the grain as the cut list says. Bevel both ends of the face
   and the top's front edge at 26.6°, one saw setting; the face is a parallelogram, so cut
   its second end after turning the board round in its own plane, not after flipping it over
   (flipped, you get a trapezoid). Glue on the cutting templates (`out/cutting_templates.pdf`,
   printed at 100 %, the 100 mm bar checked) and drill every hole flat: window, slot, grommet
   hole, the shaft hole, the countersinks (the base's and the ear feet's 9.5 mm ones from
   below, centred on the through holes). Two dadoes
   right across the inside faces (router, or several saw kerfs and a chisel): the display's
   in the face, the amp strip's in the back; their open ends hide under the sides (they
   cannot be stopped: the display PCB is 85 in a 90 opening). Four 2 mm pilots in the display
   dado's floor, 4 deep with a depth stop (the floor is 8). Handle the face gently until it is
   between the sides: beside the window it is only 8 thick. The notch in the left side's
   bottom edge the same way. In the chin, the switch pocket comes first, from inside, the
   chin clamped flat on a backing board: the 20 mm hole saw 15 deep, not through (its pilot
   drill goes through), break the plug out, then from the front the hole saw, guided by the
   pilot hole, cuts the 20 hole, filed out to 20.5, and the pocket is chiselled out to 26
   (the floor stays 3). The pot's PCB pocket as its 24 × 27 rectangle from inside (router,
   or drill out and chisel: a Forstner circle that size, centred 17.5 up, would break the
   chin's bottom edge), the body pocket with the 18 mm flat bit, 15 deep, centred on the
   shaft: its spur breaks through where the shaft hole goes, so the 8 mm shaft hole is
   drilled after it, from the front. Pilot every screw hole.
2. Fit the M4 inserts (6 mm holes, 13 deep): 2 in the chin's bottom edge and 1 in each side's
   bottom edge, plus 4 in the base for the ear feet.
3. Dry-assemble on a flat board: screw the left side to the chin, face, top and back edges
   (2.5 mm pilots, steel screws), then the right side. Check that it is square, that the
   top's bevel runs on from the face's slope without a step, and sand the bottom flat.
4. Take it apart, break the sharp edges with a pass of 180 paper, sand (180 → 240), oil
   every part twice. (The rounded edges in the model are left for later, see the design rules.)
5. Fit the pot module (2 screws in its pocket) and the switch on the chin, the knob on the
   shaft. Reassemble with brass screws, but leave the back panel off: screw the sides to
   the chin, face and top only.
6. Through the open back, lay the display in its dado on its 4 spacers (2 washers each) and drive its 4 screws
   from inside (the screwdriver stands square to the face, which is only possible while the
   back is off: with it on, the driver hits the back panel 32 mm behind the top screws).
   Then fit the back panel with its 4 side screws. Give each cable a plug and 10 cm of slack.
7. The ESP32 on its perfboard goes at the back left, the perfboard on the base template's
   4 pilots (all 4 screws go in now, with the shell off). Screw a
   cleat to each side from inside, against the back (the side templates show them and the
   two pilots, 2.5 mm, 10 deep, from inside), a foam pad on each, and from below lay the amp
   strip on them with its back edge in the dado and its screw terminals behind the window;
   tie its wire loops up so they hang no more than 18 mm: the ESP32 lies under them. Pass the adapter's lead through the grommet and tie a knot
   inside. Feet underneath if you like.
8. The ESP32 on the base talks to three things in the shell: the display, the knob and the
   amp strip (I2S and its 5 V). Plug those in and lower the shell onto the base: the ESP32's
   port end enters the left side's notch, its back end and the perfboard's rear edge the
   back's pocket, and its USB port lands behind the slot. Fit the 4 M4 screws from below.
9. Ears: screw each plate onto its foot from below (2 M4 up through the foot's back edge into
   the plate's inserts) and push the speaker's grommet pins into the plate's two holes, then
   fit the foot to a base wing with 2 M4 screws from above; both sit in front of the plate.
   An ear can also stand alone.

**Service:** unplug the keyboard, undo the clamp and the 4 base screws, and lift the
shell off. The ears stay on the base.

**Speaker leads:** cut the TV's JST plugs off, strip 7 mm, twist (or fit ferrules) and clamp
the leads in the green terminals from outside. Each MAX98357 output is bridged, with no
ground side: never join two channels on one stereo 3.5 mm jack. A mono jack per speaker is
fine.
