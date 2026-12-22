# ESP32-CAM plugin board v5

A robot board for children's workshops. An ESP32-CAM plugs into it and drives:

- 2 motors through L9110 drivers
- 4 TX1812 NeoPixels
- 16 LEDs on two PCF8574A I²C expanders
- a 0.96" OLED
- a buzzer
- 3 buttons

A USB-C TP4056 charger charges a single lithium cell.

Article (FR/EN/AR): <https://abourdim.github.io/wiki/cam-plugin-v5-esphome-en.html>

## Folders

| Folder / file | What it is |
|---|---|
| `2wd_camera_robot_leds.kicad_pro`, `.kicad_sch`, `.kicad_pcb` | The KiCad 9 project (it opens in KiCad 10 too). Keep these, `fp-lib-table` and `fabrication-toolkit-options.json` at the top: KiCad and its plugins look for them here. |
| `lib/`, `kicad_parts/` | Project symbols, footprints and 3D models (`${KIPRJMOD}/kicad_parts/...`). |
| `3d_values/` | 3D models with the value printed on each resistor and capacitor, plus `values_3d_preview.png`. |
| `bom/` | Interactive BOM (`ibom.html`), written by the InteractiveHtmlBom plugin. |
| `production/` | JLCPCB files written by the Fabrication Toolkit plugin: gerber zip, `bom.csv`, `positions.csv`, `designators.csv`, `netlist.ipc`. |
| `gerber_2wd_camera_robot_leds/` | Gerbers. |
| `firmware/` | ESPHome firmware and `launch.sh`: check, install, compile, flash over USB or Wi-Fi, logs, production test, demos, battery test. Run `./launch.sh` for the menu. |
| `simulator/` | The assembly bench: children place every part on the bare board and power it on in the browser (FR/EN/AR). `simulator/tools/README.md` explains how to rebuild it after a board change. |
| `business/` | `order.html`: what to order from LCSC for N boards, with stock and prices. `costing.html` and `costing_v5.xlsx`: cost per board, kit and robot, and the profit at a given price. |
| `laser/` | Laser files. `cut4.svg` is the board-shaped plate, `BallCaster_W420.svg` is the caster template, `gerber_2wd_camera_robot_leds.lbrn2` is the LightBurn project. |
| `routing/` | Freerouting input files (`.dsn`) from the autorouting of the PCB. |
| `2wd_camera_robot_leds-backups/` | KiCad's automatic backups and older copies of the PCB. Not in git. |

## Common tasks

- **Edit the board:** open `2wd_camera_robot_leds.kicad_pro` in KiCad 9 or later.
- **Order PCBs:** run Fabrication Toolkit in the PCB editor, then upload the newest zip in `production/` (currently `esp32_cam_plugin_v5.2.zip`) to JLCPCB.
- **Order parts:** open `business/order.html`, set the number of boards, then click *Copy part list* and paste it into the LCSC BOM tool.
- **Flash the firmware:** run `cd firmware && ./launch.sh`. Copy `secrets.yaml.example` to `secrets.yaml` first, and never commit `secrets.yaml`.
- **Price a kit:** open `business/costing.html` and edit the prices, minutes and selling prices. It keeps your edits in the browser. `costing_v5.xlsx` is the same costing as a spreadsheet.
- **Practise assembly:** open `simulator/assembly_bench.html`.

## Not in git

KiCad lock files (`~*.lck`), backups, `.before_*` snapshots, `firmware/secrets.yaml`, `firmware/.esphome/` and the battery logs `firmware/battery_*.csv`.
