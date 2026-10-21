# Clearances (computed from the model by check_fit.py)

Minimum distance between each internal part and every other part or panel. 0.0 = touching.
Pairs marked *seated* touch by design (a part lying on or in its wood).

| mm | part | and |
|---|---|---|
| 0.0 | Amp | Back *seated* |
| 0.0 | Display_glass | Face *seated* |
| 0.0 | Display_spacer_1 | Face *seated* |
| 0.0 | Display_spacer_2 | Face *seated* |
| 0.0 | Display_spacer_3 | Face *seated* |
| 0.0 | Display_spacer_4 | Face *seated* |
| 0.0 | ESP32 | Side_left *seated* |
| 0.0 | ESP32_board | Base *seated* |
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
| 1.0 | Display_spacer_3 | Side_right |
| 1.0 | Display_spacer_4 | Side_right |
| 1.0 | ESP32_board | Side_left |
| 1.0 | Pot_shaft | Chin *seated* |
| 1.0 | Amp_bridges | Back *seated* |
| 1.0 | Amp_wires | Back |
| 1.0 | Amp_wires | Cleat_left *seated* |
| 1.0 | Amp_wires | Cleat_right *seated* |
| 1.0 | ESP32 | Chin |
| 1.0 | ESP32 | Cleat_left |
| 1.0 | ESP32 | Switch_body |
| 1.0 | ESP32_board | Chin |
| 1.2 | Adapter_lead | Back *seated* |
| 1.6 | ESP32_board | Amp_wires |
| 1.6 | Pot_pins | Chin *seated* |
| 1.6 | ESP32 | Base *seated* |
| 2.0 | Switch_rocker | Chin |
| 2.0 | Display_carrier | Side_right |
| 2.0 | Amp_wires | Base |
| 2.7 | Amp_bridges | Cleat_left |
| 2.7 | Amp_bridges | Cleat_right |
| 3.6 | Display_back | Face *seated* |
| 3.9 | ESP32 | Switch_pins |
| 4.0 | Display_pcb | Side_left |
| 4.0 | Display_spacer_1 | Side_left |
| 4.0 | Display_spacer_2 | Side_left |
| 5.0 | Amp | Side_right |
| 5.0 | Amp | Side_left |
| 5.0 | Display_back | Side_left |
| 5.0 | Amp | Cleat_left *seated* |
| 5.0 | Amp | Cleat_right *seated* |
| 5.4 | ESP32_board | Cleat_left |
| 5.5 | Pot_pcb | Base |
| 6.0 | Display_carrier | Chin |
| 6.6 | Switch_pins | Chin *seated* |
| 7.3 | Display_pcb | Chin |
| 7.4 | ESP32 | Pot_pcb |
| 7.7 | ESP32 | Switch_clip_l |
| 7.7 | ESP32 | Switch_clip_r |

## Side screws

6 per side at (y, z): (10.0, 20.0), (13.4, 44.5), (39.9, 97.5), (60.5, 110.0), (71.0, 16.0), (71.0, 84.0)
closest pair: 24.1 mm between (39.9, 97.5) and (60.5, 110.0)
distance from the outline: 10.0, 10.0, 10.0, 10.0, 10.0, 10.0
in the wood: (10.0, 20.0) Chin 100%, (13.4, 44.5) Face 100%, (39.9, 97.5) Face 100%, (60.5, 110.0) Top 100%, (71.0, 16.0) Back 100%, (71.0, 84.0) Back 100%

## Base screws

at (x, y): (-38, 9.0), (38, 9.0), (-38, 72.0), (38, 72.0)

**Result:** no clearance under 1 mm except seated pairs; screws no closer than 24.1 mm, 10.0-10.0 mm from the outline, every side screw entirely in its panel.
