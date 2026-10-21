# Clearances (computed from the model by check_fit.py)

Minimum distance between each internal part and every other part or panel. 0.0 = touching.
Pairs marked *seated* touch by design (a part lying on or in its wood).

| mm | part | and |
|---|---|---|
| 0.0 | Amp | Back *seated* |
| 0.0 | ESP32 | Base *seated* |
| 0.0 | ESP32 | Side_left *seated* |
| 0.0 | Pot | Chin *seated* |
| 0.0 | Pot_pcb | Chin *seated* |
| 0.0 | Switch_bezel | Chin *seated* |
| 0.0 | Switch_clip_l | Chin *seated* |
| 0.0 | Switch_clip_r | Chin *seated* |
| 0.0 | Display_glass | Face *seated* |
| 0.2 | Switch_body | Chin *seated* |
| 0.5 | Display_carrier | Face *seated* |
| 0.5 | Display_pcb | Face *seated* |
| 0.5 | Knob | Chin *seated* |
| 0.6 | Amp_block_1 | Back *seated* |
| 0.6 | Amp_block_2 | Back *seated* |
| 1.0 | Pot_shaft | Chin *seated* |
| 1.0 | Amp_bridges | Back *seated* |
| 1.0 | Amp_wires | Back |
| 1.0 | Amp_wires | Cleat_left *seated* |
| 1.0 | Amp_wires | Cleat_right *seated* |
| 1.0 | Display_pcb | Side_right |
| 1.0 | ESP32 | Chin |
| 1.0 | ESP32 | Cleat_left |
| 1.0 | ESP32 | Switch_body |
| 1.2 | Adapter_lead | Back *seated* |
| 1.6 | Pot_pins | Chin *seated* |
| 2.0 | Switch_rocker | Chin |
| 2.0 | Amp_wires | Base |
| 2.0 | Display_carrier | Side_right |
| 2.0 | ESP32 | Switch_pins |
| 2.5 | Display_carrier | Top |
| 2.7 | Amp_bridges | Cleat_left |
| 2.7 | Amp_bridges | Cleat_right |
| 3.6 | Display_back | Face *seated* |
| 4.0 | Display_pcb | Side_left |
| 5.0 | Amp | Side_left |
| 5.0 | Display_back | Side_left |
| 5.0 | Amp | Cleat_left *seated* |
| 5.0 | Amp | Cleat_right *seated* |
| 5.0 | Amp | Side_right |
| 5.5 | Pot_pcb | Base |
| 5.8 | Switch_body | Face |
| 6.6 | Switch_pins | Chin *seated* |
| 6.7 | ESP32 | Switch_clip_l |
| 6.7 | ESP32 | Switch_clip_r |
| 7.0 | Display_carrier | Chin |
| 7.3 | Pot_pins | Face |
| 7.4 | ESP32 | Pot_pcb |
| 7.6 | Pot_pcb | Face |

## Side screws

5 per side at (y, z): (12.1, 41.8), (39.2, 96.0), (67.1, 96.0), (71.0, 16.0), (71.0, 70.0)
closest pair: 26.3 mm between (67.1, 96.0) and (71.0, 70.0)
distance from the outline: 10.0, 10.0, 10.0, 10.0, 10.0
in the wood: (12.1, 41.8) Face 100%, (39.2, 96.0) Face 100%, (67.1, 96.0) Top 100%, (71.0, 16.0) Back 100%, (71.0, 70.0) Back 100%

## Base screws

at (x, y): (-38, 9.0), (38, 9.0), (-38, 72.0), (38, 72.0)

**Result:** no clearance under 1 mm except seated pairs; screws no closer than 26.3 mm, 10.0-10.0 mm from the outline, every side screw entirely in its panel.
