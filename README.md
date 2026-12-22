# 2WD Camera Robot LEDs

| Top | Bottom |
|---|---|
| ![Top of the robot: camera, OLED, LEDs and bumper switches](2wd_camera_robot_leds.png) | ![Bottom of the robot: motors, ball caster and two RGB LEDs](2wd_camera_robot_leds2.png) |

A two-wheel robot board for children's workshops. An ESP32-CAM plugs into it and drives:

- 2 motors through L9110 drivers
- 4 addressable RGB LEDs (XL-5050RGBC-2812B, WS2812B type)
- 16 LEDs (8 yellow, 8 green) on two PCF8574A I²C expanders
- a 0.96" OLED (128x64)
- a buzzer
- 1 push button and 2 micro switches used as bumpers

It runs from a single lithium cell, charged over USB-C by a TP4056. The board protects the cell against reversed polarity, over-charge, over-discharge and over-current.

Current board version: **v5.2**. This project was called `esp32_cam_plugin` before.

Article (FR/EN/AR), written for v5: <https://abourdim.github.io/wiki/cam-plugin-v5-esphome-en.html>

## Status

> **Do not order v5.2 boards yet.**
>
> - The power switch U6 is rated 0.5 A but carries the motors, the ESP32 and the LEDs. This needs a design change first.
> - The files in `production/` were exported before the project was renamed and the labels were moved. They must be exported again.

Also out of date: the assembly simulator, the interactive BOM and `mech_side_view.png` still show v5.1, without the battery protection parts. The full list is in `TODO.html`.

## Folders

| Folder / file | What it is |
|---|---|
| `2wd_camera_robot_leds.kicad_pro`, `.kicad_sch`, `.kicad_pcb` | The KiCad 9 project (it opens in KiCad 10 too). Keep these, `fp-lib-table` and `fabrication-toolkit-options.json` at the top: KiCad and its plugins look for them here. |
| `lib/`, `kicad_parts/` | Project symbols, footprints and 3D models (`${KIPRJMOD}/kicad_parts/...`). |
| `3d_values/` | 3D models with the value printed on each resistor and capacitor, plus `values_3d_preview.png`. |
| `bom/` | Interactive BOM (`ibom.html`), written by the InteractiveHtmlBom plugin. Still the v5.1 board. |
| `production/` | JLCPCB files written by the Fabrication Toolkit plugin: gerber zip, `bom.csv`, `positions.csv`, `designators.csv`, `netlist.ipc`. |
| `gerber_2wd_camera_robot_leds/` | Gerbers. |
| `firmware/` | ESPHome firmware and `launch.sh`: check, install, compile, flash over USB or Wi-Fi, logs, production test, demos, battery test. Run `./launch.sh` for the menu. |
| `simulator/` | The assembly bench: children place every part on the bare board and power it on in the browser (FR/EN/AR). `simulator/tools/README.md` explains how to rebuild it after a board change. |
| `business/` | `order.html`: what to order from LCSC for N boards, with stock and prices. `costing.html` and `costing_v5.xlsx`: cost per board, kit and robot, and the profit at a given price. |
| `laser/` | Laser files. `cut4.svg` is the board-shaped plate, `BallCaster_W420.svg` is the caster template, `gerber_2wd_camera_robot_leds.lbrn2` is the LightBurn project. |
| `TODO.html`, `session_2026-12-02_hardware_review.html` | What is left to do, and the notes of the v5.2 hardware review. |
| `2wd_camera_robot_leds.png`, `2wd_camera_robot_leds2.png` | 3D views of the v5.2 board, top and bottom, exported from KiCad. |
| `chassis.svg` | Chassis outline. |
| `mech_3d_view.png`, `mech_side_view.png` | The same v5.2 top view, and an older side view (v5.1). |
| `routing/` | Freerouting input files (`.dsn`) from the autorouting of the PCB. |
| `2wd_camera_robot_leds-backups/` | KiCad's automatic backups. Not in git. |

## Common tasks

- **Edit the board:** open `2wd_camera_robot_leds.kicad_pro` in KiCad 9 or later.
- **Order PCBs:** see *Status* first. Run Fabrication Toolkit in the PCB editor, then upload the newest zip in `production/` (currently `esp32_cam_plugin_v5.2.zip`) to JLCPCB.
- **Order parts:** open `business/order.html`, set the number of boards, then click *Copy part list* and paste it into the LCSC BOM tool.
- **Flash the firmware:** run `cd firmware && ./launch.sh`. Copy `secrets.yaml.example` to `secrets.yaml` first, and never commit `secrets.yaml`.
- **Price a kit:** open `business/costing.html` and edit the prices, minutes and selling prices. It keeps your edits in the browser. `costing_v5.xlsx` is the same costing as a spreadsheet.
- **Practise assembly:** open `simulator/assembly_bench.html`.

## Not in git

KiCad lock files (`~*.lck`), backups, `.before_*` snapshots, `firmware/secrets.yaml`, `firmware/.esphome/` and the battery logs `firmware/battery_*.csv`.
