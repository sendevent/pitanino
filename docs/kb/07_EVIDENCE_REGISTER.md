# Evidence register

| Claim | Classification | Basis |
|---|---|---|
| ESP32-S3 DevKitC-1 N16R8, ILI9341/XPT2046, 2x MAX98357, potentiometer, Keystation 61 MK3 | Historical project context | Recovered earlier discussion |
| Proposed GPIO map 8–20 | Proposed, unverified as-built | Recovered earlier assistant proposal |
| >=10 simultaneous notes and ADSR | User requirement | Recovered earlier user statement |
| Keystation dead after USB/power changes | Reported symptom | Earlier troubleshooting recap |
| ~9 V barrel, ~5 V USB, ~4 V switch bus | User-measured/reported | Prior and latest messages |
| U1 pins `(3.2, 3.2, 0)` with jumper | User-measured/reported | Current conversation |
| Jumper restores signs of life | User-observed | Current conversation |
| Jumper is from switch rail to U1 | User-confirmed | Current conversation |
| Jumper bypasses a defective series element | Hypothesis | Inferred, not proven |
| U1 is a 3.3 V regulator | Hypothesis | Assistant guess, unverified |
| Exact regulator pin assignment | Unknown | No reliable part ID/pinout |
| USB MIDI enumeration restored | Unknown | Test requested, no result |
| Jumper safe for permanent use | Unknown | Protection topology not checked |

## Source limitations
This archive draws on the currently available conversation, a condensed record of earlier troubleshooting, and recovered historical context. It does **not** contain complete raw messages, timestamps for every electrical measurement, original images, or code. Conflicting readings are preserved rather than silently reconciled.
