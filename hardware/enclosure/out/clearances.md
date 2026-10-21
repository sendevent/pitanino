# Clearances (computed from the model by check_fit.py)

Minimum distance between each internal part and every other part or panel. 0.0 = touching.
Pairs marked *seated* touch by design (a part lying on or in its wood).

| mm | part | and |
|---|---|---|
| 0.0 | Amp | Back *seated* |
| 0.0 | Display_glass | Face *seated* |
| 0.0 | ESP32 | Base *seated* |
| 0.0 | ESP32 | Side_left *seated* |
| 0.0 | Pot | Chin *seated* |
| 0.0 | Pot_pcb | Chin *seated* |
| 0.0 | Switch_bezel | Chin *seated* |
| 0.0 | Switch_clip_l | Chin *seated* |
| 0.0 | Switch_clip_r | Chin *seated* |
| 0.2 | Switch_body | Chin *seated* |
| 0.5 | Display_carrier | Face *seated* |
| 0.5 | Display_pcb | Face *seated* |
| 0.5 | Knob | Chin *seated* |
| 0.6 | Amp_block_1 | Back *seated* |
| 0.6 | Amp_block_2 | Back *seated* |
| 1.0 | Display_pcb | Side_right |
| 1.0 | Pot_shaft | Chin *seated* |
| 1.0 | Amp_bridges | Back *seated* |
| 1.0 | Amp_wires | Back |
| 1.0 | Amp_wires | Cleat_left *seated* |
| 1.0 | Amp_wires | Cleat_right *seated* |
| 1.0 | ESP32 | Chin |
| 1.0 | ESP32 | Cleat_left |
| 1.0 | ESP32 | Switch_body |
| 1.2 | Adapter_lead | Back *seated* |
| 1.6 | Pot_pins | Chin *seated* |
| 1.8 | Display_carrier | Chin |
| 2.0 | Switch_rocker | Chin |
| 2.0 | Display_carrier | Side_right |
| 2.0 | Amp_wires | Base |
| 2.7 | Amp_bridges | Cleat_left |
| 2.7 | Amp_bridges | Cleat_right |
| 2.9 | Display_pcb | Chin |
| 3.6 | Display_glass | Chin |
| 3.6 | Display_back | Face *seated* |
| 4.0 | Display_pcb | Side_left |
| 4.5 | Switch_bezel | Face |
| 5.0 | Amp | Side_left |
| 5.0 | Amp | Side_right |
| 5.0 | Display_back | Side_left |
| 5.0 | Amp | Cleat_left *seated* |
| 5.0 | Amp | Cleat_right *seated* |
| 5.9 | Display_carrier | Switch_body |
| 6.0 | ESP32 | Switch_pins |
| 6.0 | Switch_body | Face |
| 6.0 | Knob | Face |
| 6.5 | Pot_pcb | Face |
| 6.6 | Switch_pins | Chin *seated* |
| 7.4 | ESP32 | Pot_pcb |
| 7.4 | Display_carrier | Pot_pins |
| 7.5 | Pot_pins | Face |
| 7.5 | Switch_rocker | Face |

## Side screws

5 per side at (y, z): (10.7, 39.1), (36.2, 90.0), (65.6, 90.0), (71.0, 16.0), (71.0, 64.0)
closest pair: 26.6 mm between (65.6, 90.0) and (71.0, 64.0)
distance from the outline: 10.0, 10.0, 10.0, 10.0, 10.0

## Base screws

at (x, y): (-38, 9.0), (38, 9.0), (-38, 72.0), (38, 72.0)

**Result:** no clearance under 1 mm except seated pairs; screws no closer than 26.6 mm, 10.0-10.0 mm from the outline.
