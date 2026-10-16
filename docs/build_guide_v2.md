# v2 rebuild on the spare board: step by step

Moving everything from the main board (its Wi-Fi radio is faulty) to the spare.
Work through it top to bottom and tick as you go. Wire IDs (P1, D6, ...) are the
rows of `hardware/harness/checklist.html`; print it next to this guide. The 3D view
is `hardware/harness/harness.html`.

**Rules for the whole job**
- Power off (adapter out of the wall) whenever you solder or unsolder.
- Never plug the laptop into the "USB" port while the adapter is on.
- Polyethylene insulation (Cat6) melts easily: quick joints, iron off the wire.
- After each stage there is a test. Don't go on until it passes.

## 0. Tools and materials

- [ ] Soldering iron, solder, flux, desoldering wick or pump, side cutters, stripper (or a sharp knife)
- [ ] Multimeter
- [ ] 1.5 m of Cat6 cable, stripped to its 8 cores (see "Cat6 to strip" in the checklist)
- [ ] Heat-shrink tube (or electrical tape), masking tape for the flags, a pen
- [ ] Capacitors: C1 1000 uF 10 V (or more volts), C2 220 uF 10 V
- [ ] Small perfboard for the ESP32 (it must end before the antenna) and the amp strip (the old one can stay)
- [ ] Standoffs or hot glue, if you want the boards fixed to the base board
- [ ] Printed checklist (A4, 4 pages), the last page cut into tape flags

## 1. Measure the speakers

For each speaker, disconnected from its amp:

- [ ] **Resistance:** multimeter on the 200 Ω range, probes on the two terminals. Note it here:
      left `____ Ω`, right `____ Ω`. About 3-4 Ω = 4 Ω speaker (best, ~3 W), about
      6-7 Ω = 8 Ω (~1.8 W, fine), 12 Ω or more = 16 Ω (it will stay quiet).
- [ ] **Polarity:** look for a red dot, "+" or the wider tab. If there is no mark,
      touch a 1.5 V battery to the terminals for a moment. The cone moves **out**:
      the battery's + is on the speaker's +. Mark + on both speakers with a pen.
- [ ] Check that the speaker leads reach: left about 50 cm, right about 30 cm from the
      amps (the 3D view shows the route). If they are short, add speaker wire.

## 2. Check the other parts

- [ ] **Adapter:** plug it in, multimeter on DC volts on its two wires. Mark which is + (B2).
      It should read about 5.1-5.6 V.
- [ ] **Display module:** turn it over. Its jumper **J1 must be open** (B3): VCC gets 5 V
      and the module's own regulator makes 3.3 V. J1 shorted with 5 V would kill it.
- [ ] **Knob module:** note how its 3 pins are labelled (VCC / OUT / GND, or + / S / -).
- [ ] **Capacitors:** the stripe marks the - leg (it goes to GND). The long leg is +.

## 3. Prepare the spare board (with me at the laptop)

The spare runs a test build now. This gets it the real firmware and your data
before anything is soldered to it.

- [ ] **Back up the main board's data.** Adapter off, keyboard unplugged, laptop into the
      main board's "USB" port, hold BOOT, tap RST, release BOOT. Tell me. I read its
      storage (practice history, your songs) so it can go onto the spare.
- [ ] **Flash the spare.** Laptop into the spare's "USB" port, BOOT + RST the same way.
      Tell me: I flash the normal firmware with the piano sounds and copy the data over.
      (`./build.sh flash-usb main --with-piano`)
- [ ] **B1: the USB-OTG mod** (the keyboard's 5 V). Laptop unplugged. On the spare,
      short the **middle** of the three diodes stacked next to the "USB" port, as on
      the main board: a blob of solder or a wire link across its two ends. Leave
      the bottom one (IN-OUT) alone.
- [ ] **Test B1:** multimeter on continuity (beep). The "USB" port's VBUS (the outer
      pins of the USB-C socket, or the pad of the diode that goes to it) should beep
      to the board's 5V rail (the left ends of the three diodes). The IN-OUT diode
      must still be a diode: in diode mode, 5V pin -> rail reads about 0.2-0.4 V
      (shorted would read 0).

From now on the "USB" port is for the keyboard. To flash again: adapter off,
keyboard out, then the laptop.

## 4. Take the old setup apart

- [ ] Photograph everything from above and close up (ESP32 pins, amps, display strip):
      if anything is unclear later, the photos tell what was where.
- [ ] Adapter out of the wall, keyboard and laptop unplugged.
- [ ] **Display:** pull it off its perfboard strip if it is plugged in. If it is wired on that
      strip, keep the strip (the new wires can go onto it) and unsolder the old
      wires from it.
- [ ] **Amps:** unsolder all the old wires from the amp strip (keep the amps on the strip
      if they sit well; otherwise unsolder them too).
- [ ] **Knob:** unsolder its 3 wires.
- [ ] **Main ESP32 board:** cut its wires about 1 cm from the board (no need to
      unsolder: it stays as it is, as a spare part / for the record).
- [ ] Clean every pin you will solder to again: wick off the old solder so the pins are
      bare and shiny.
- [ ] Old capacitors (1000 uF if you had one at the amps): keep for C1 if the value fits.

## 5. Mount the boards

- [ ] **ESP32 perfboard:** push the spare's header pins through a perfboard that ends at the
      module, so the **antenna sticks out past its edge** (nothing under it). The USB-C
      ports at the edge that will face the box's back wall. Solder the four corner pins
      only (it just holds the board; all the wiring is on the ESP32's top face).
- [ ] **Amp strip:** both amps on the strip, headers towards the front, terminals at the
      back (as in the 3D view). C1 at the right end, across the strip's 5V and GND rails
      (two bare wires along the strip, or solder bridges along the holes).
- [ ] Lay the parts out on the base board like the 3D view (top view button).
      Fix them (standoffs / hot glue) only after the tests.

## 6. Wire it, in stages

Cut each piece by the "Cut" column, strip 8 mm at each end, tape its flag on near each
end, then tick **cut**. Solder, tick **end 1** / **end 2**. Beep it end to end before you
tick **beep**: and check it does **not** beep to its neighbours.

### Stage A: amp strip and power

- [ ] **G1, G2:** GAIN to GND on each amp (short wire, skips over SD).
- [ ] **G3:** 5V rail -> amp R VIN -> amp L VIN (2 cores).
- [ ] **G4:** GND rail -> amp R GND -> amp L GND (2 cores).
- [ ] **C1** on the rails, stripe to GND.
- [ ] **P1:** adapter + -> switch. **P2:** switch -> 5V rail (2 cores). **P3:** adapter - -> GND rail (2 cores).
- [ ] **Test A:** switch off, adapter in. Switch on: amp L VIN-GND and amp R VIN-GND read
      about 5 V. Switch off: 0 V. Adapter out again.

### Stage B: ESP32 power

- [ ] **C2** straight onto the ESP32's **5V** and **GND** pins on its top face (they are
      neighbours, at the USB end of the signal header), stripe to GND.
- [ ] **P4:** 5V rail -> splice by the ESP32 (2 cores) -> ESP32 5V pin. Leave the
      splice's display branch for stage C (or solder it now and tape the free end).
- [ ] **P5:** GND rail -> splice (2 cores) -> ESP32 GND pin. Display and knob branches:
      same as P4.
- [ ] Heat-shrink / tape both splices (B4).
- [ ] **Test B:** adapter in, switch on. The ESP32's LED lights up; its 3V3 pin reads
      about 3.3 V. Without the display it shows nothing else; that is fine. Switch off.

### Stage C: display

- [ ] **D1-D9** from the ESP32 pins, and the display ends of the P4 / P5 branches (VCC, GND).
- [ ] **D6, D7, D8 joins:** at the display, the short second piece from SDI to T_DIN,
      SCK to T_CLK, SDO to T_DO.
- [ ] Twist the 11 wires loosely and tape every 5-7 cm.
- [ ] **Test C:** power on. The screen shows the home screen. Tap a button: touch
      works (if the taps land off target: Settings > Touch, calibrate). Switch off.

### Stage D: knob

- [ ] **K1** (3V3 -> knob VCC), **K2** (IO4 -> knob OUT), and the knob end of P5's branch (GND).
- [ ] **Test D:** power on, turn the knob: the volume pop-up follows it from 0 to max.

### Stage E: amps and speakers

- [ ] **A1, A2, A3** from the ESP32 to amp L, then the short pieces amp L -> amp R.
- [ ] **S1, S2:** amp OUT+ to speaker +, OUT- to speaker - (marked in step 1), leads twisted.
- [ ] **Test E:** power on: the start-up chime from both speakers. Play loud low notes
      with the speakers side by side, facing you: then swap one speaker's two wires
      for a moment. The way with **more bass** is right (it should be the + to + way).

### Stage F: keyboard and everything together

- [ ] Keyboard into the "USB" port, its POWER switch on: its name on the screen, keys
      play. Follow / game modes work, the volume knob works while playing.
- [ ] Wi-Fi: the status icon connects (this is the point of the whole move).
- [ ] Play loud chords at full volume for a minute: no resets, no crackle. If it is
      too quiet or distorts, tell me (firmware level / limiter).

## 7. Tidy up

- [ ] Every row of the checklist ticked, all beeped.
- [ ] Bundles twisted and taped, no wire pulling on a joint (a loop of slack near each end).
- [ ] Nothing within 1 cm of the antenna end.
- [ ] Fix the boards (standoffs / hot glue). For the box later: the USB-C ports stay at
      the back edge.
