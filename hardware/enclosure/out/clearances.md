# Clearances (computed from the model by check_fit.py)

Minimum distance between each internal part and every other part or panel. 0.0 = touching.
Pairs marked *seated* touch by design (a part lying on or in its wood).

| mm | part | and |
|---|---|---|
| 0.0 | Amp_spacer_1 | Bar *seated* |
| 0.0 | Amp_spacer_2 | Bar *seated* |
| 0.0 | Bar_dowel_1 | Side_left *seated* |
| 0.0 | Bar_dowel_2 | Side_right *seated* |
| 0.0 | Bar_dowel_3 | Side_left *seated* |
| 0.0 | Bar_dowel_4 | Side_right *seated* |
| 0.0 | Display_glass | Face *seated* |
| 0.0 | Display_spacer_1 | Face *seated* |
| 0.0 | Display_spacer_2 | Face *seated* |
| 0.0 | Display_spacer_3 | Face *seated* |
| 0.0 | Display_spacer_4 | Face *seated* |
| 0.0 | ESP32_board | Base *seated* |
| 0.0 | Plate_1 | Back *seated* |
| 0.0 | Plate_2 | Back *seated* |
| 0.0 | Pot_pcb | Chin *seated* |
| 0.0 | Pot_washer | Chin *seated* |
| 0.0 | Switch_bezel | Chin *seated* |
| 0.0 | Switch_clip_l | Chin *seated* |
| 0.0 | Switch_clip_r | Chin *seated* |
| 0.1 | Bar_dowel_1 | Bar *seated* |
| 0.1 | Bar_dowel_2 | Bar *seated* |
| 0.1 | Bar_dowel_3 | Bar *seated* |
| 0.1 | Bar_dowel_4 | Bar *seated* |
| 0.2 | Pot_bushing | Chin *seated* |
| 0.2 | Pot_lug | Chin *seated* |
| 0.2 | Switch_body | Chin *seated* |
| 0.3 | Pot_pins | Chin *seated* |
| 0.5 | Display_carrier | Face *seated* |
| 0.5 | Display_pcb | Face *seated* |
| 0.5 | OTG_socket | Back *seated* |
| 0.5 | Pot_nut | Chin *seated* |
| 1.0 | Plate_1_tab_1 | Back *seated* |
| 1.0 | Plate_1_tab_2 | Back *seated* |
| 1.0 | Plate_2_tab_1 | Back *seated* |
| 1.0 | Plate_2_tab_2 | Back *seated* |
| 1.0 | Amp | Back |
| 1.0 | Amp_wires | Bar |
| 1.0 | ESP32_board | Back |
| 1.2 | Adapter_lead | Back *seated* |
| 1.5 | Display_back | Face *seated* |
| 1.6 | Pot | Chin *seated* |
| 1.6 | ESP32 | Base *seated* |
| 2.0 | Switch_rocker | Chin |
| 2.0 | Amp_wires | Back |
| 2.0 | OTG_socket | Bar |
| 2.4 | Display_carrier | Amp_block_1 |
| 2.4 | Display_carrier | Amp_block_2 |
| 2.7 | ESP32 | Adapter_lead |
| 3.0 | Plate_1_body | Back |
| 3.0 | Plate_2_body | Back |
| 3.4 | OTG_plug | Base |
| 3.5 | ESP32 | Back |
| 3.6 | Pot_shaft | Chin *seated* |
| 3.6 | Bar_dowel_3 | Back |
| 3.6 | Bar_dowel_4 | Back |
| 4.0 | Knob | Chin *seated* |
| 4.2 | Adapter_lead | Bar |
| 6.0 | Display_carrier | Chin |
| 6.0 | Display_back | Amp_block_2 |
| 6.2 | Adapter_lead | Side_left |
| 6.6 | Switch_pins | Chin *seated* |
| 7.0 | Amp | Bar *seated* |
| 7.0 | Plate_1 | Plate_2 |
| 7.0 | Plate_1 | Top |
| 7.0 | Plate_2 | Top |
| 7.2 | Bar_dowel_1 | Bar_dowel_3 |
| 7.2 | Bar_dowel_2 | Bar_dowel_4 |
| 7.3 | Display_pcb | Chin |
| 7.9 | ESP32 | Bar |
| 7.9 | Amp_spacer_1 | Bar_dowel_3 |
| 7.9 | Amp_spacer_2 | Bar_dowel_4 |

## Side screws

6 per side at (y, z): (10.0, 20.0), (13.4, 44.5), (39.9, 97.5), (60.5, 110.0), (71.0, 30.0), (71.0, 84.0)
closest pair: 24.1 mm between (39.9, 97.5) and (60.5, 110.0)
distance from the outline: 10.0, 10.0, 10.0, 10.0, 10.0, 10.0
in the wood: (10.0, 20.0) Chin 100%, (13.4, 44.5) Face 100%, (39.9, 97.5) Face 100%, (60.5, 110.0) Top 100%, (71.0, 30.0) Back 100%, (71.0, 84.0) Back 100%

## Base screws

at (x, y): (-45, 9.0), (45, 9.0), (-71.0, 39), (71.0, 39)

**Result:** no clearance under 1 mm except seated pairs; screws no closer than 24.1 mm, 10.0-10.0 mm from the outline, every side screw entirely in its panel.
