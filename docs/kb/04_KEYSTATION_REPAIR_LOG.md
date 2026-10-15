# M-Audio Keystation repair — diagnostic log

## Symptom
Keystation became completely unresponsive after changes involving USB/power wiring: no LEDs and no USB enumeration. Board was opened; both sides were photographed in the original chat (images not included here).

## Power sources
- External barrel adapter nominal **9 V / 0.5 A**, measured approximately **9.5 V** unloaded; about **9.2–9.3 V** at jack relative to USB shell in an earlier measurement.
- USB input nominal **5 V**.
- The user's later summary: with 9 V input, on/off switch rail ~**4.1–4.3 V**; with USB input, on/off switch rail ~**3.9–4.1 V**.
- A 7.54 V node at C47 (+) was measured on 9 V power; C52 (+) ~4.59 V in an earlier measurement. Values vary by conditions/time.

## Detailed measurements from prior troubleshooting
- Switch pins under one 9 V-powered condition, two positions: approximately `(4.56, 0.35, 0.35)` and `(4.26, 4.26, 0)` volts. The exact pin ordering and switch function were not established.
- Suspected U3 pins with 9 V source: approximately `(4.5, 0, 7.5)` V. Assistant speculated it was a regulator; **not verified**.
- Suspected U1 pins with barrel supply: roughly 0–0.3 V. With USB only: approximately `(0.43, 0.38, 0)` V.
- RESET test pad ~0.38 V when dead.
- An earlier continuity beep was reported between the ~4.5 V C52/switch node and a U1 pin at ~0.43 V, although other resistance readings conflicted. Resistance to USB shell was reported as `0.97` on a 20 MΩ range (~0.97 MΩ if read literally).
- FB7 appeared to have voltage on both sides; FB8 was reported at zero on both sides in one check. Exact component identity and measurements remain uncertain.

## Intervention and observed result
- A temporary jumper was tried from the approximately 4–4.6 V switch/C52 rail to the U1 pin previously at ~0.43 V.
- Merely touching the points did not revive the keyboard; **soldering the jumper did**: the user reported the board came to life.
- With jumper soldered, user measured **U1 three pins: `(3.2, 3.2, 0)` V**; the on/off switch was also reported ~3.2 V in that measurement, though later user clarified switch generally measures ~4.0–4.3 V with 9 V and ~3.9–4.1 V with USB. **This discrepancy is unresolved**; measurement conditions and exact probing points may differ.
- With power disconnected, user tried continuity testing from USB shell to U1 pins: **none beeped**. User said touching one pin 'switches the whole thing off'; it is unclear whether this occurred during a powered test, whether the meter shorted something, or what the pin actually is.
- The assistant prematurely asserted which U1 pin was ground/input/output and that the jumper bypassed a broken trace or ferrite. **Those assertions were never verified.**
- User subsequently tidied/shortened the jumper and reported **'done'**.
- The latest assistant requested testing USB enumeration with the jumper in place. **No result is recorded yet.**

## Hypotheses — do NOT elevate to facts
- U1 may be a regulator, but its part number, pinout and role have not been established.
- There may be a faulty series element, cracked trace, connector, switch contact or protection component in the feed path.
- The jumper may bypass current limiting or reverse-current protection; working LEDs do not prove the bypass is safe.
- USB and barrel power may converge through separate isolation elements; do not infer exact topology from voltages alone.

## Important prior mistakes
Earlier assistant messages confidently identified `F1`, `D1`, `D3`, `FB7/FB8`, `U1`, `U3` without definitive markings/schematic and suggested bridging unknown nodes (including a ~7.5 V node to a ~4.6 V node). These recommendations were **unsafe and should not be repeated**. The assistant also contradicted itself about whether the jumper carried 3.3 V or ~4 V. Trust measurements over those interpretations.
