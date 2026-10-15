# Power design and safety

1. **Do not treat the soldered repair jumper as proven safe or permanent.** It currently restores signs of life but may bypass a fuse, ferrite, diode, resistor, switch contact or other protection/isolation part.
2. **Do not bridge rails based on nominal voltages** or guessed regulator pinouts. Especially never connect a ~7.5 V node to a ~4 V node without a verified circuit diagram and analysis.
3. Identify U1 from readable package markings and datasheet, plus board trace inspection. A pin at 0 V relative to USB shell is not automatically a verified ground pin.
4. Do not use continuity/ohms mode on a powered board. The reported 'touching a pin shuts it off' incident should be investigated only with power removed and safe probing.
5. Before connecting USB and barrel power together, verify that there is no backfeed into the host PC or 9 V adapter. Test one source at a time until isolation is established.
6. If the jumper bypasses a fuse or protective component, replace the failed part with an equivalent rather than leaving the bypass unprotected.
7. The previously discussed nominal 5 V external supply reading ~5.6 V unloaded is **not automatically acceptable** for 5 V electronics. Verify voltage under representative load and during startup; use a properly regulated supply.
8. For ESP32-S3 USB host, provide regulated 5 V VBUS with current limiting/protection and common ground; observe USB connector and board specifications.
9. When taking voltage measurements on tiny pins, secure the board and use insulated fine probes to prevent adjacent-pin shorts.

This document intentionally corrects overconfident and potentially damaging suggestions from the original troubleshooting discussion.
