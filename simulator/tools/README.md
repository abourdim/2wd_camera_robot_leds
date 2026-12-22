# Rebuilding the assembly bench data

The bench (`../assembly_bench.html`) is generated from the KiCad project, so it follows the board.

1. Copy `2wd_camera_robot_leds.kicad_pcb` without its 3D models and render both sides with KiCad 10:
   `kicad-cli pcb render --side top|bottom --width 2000 --height 2000 --quality basic --preset follow_pcb_editor --background transparent -o bare_top.png bare.kicad_pcb`
2. `python extract_board.py ../../2wd_camera_robot_leds.kicad_pcb <work>`: outline, footprints, pads, courtyards -> `board.json`
3. `python calibrate.py <work>`: fits the mm -> pixel mapping of the renders on the pad positions -> `calib.json`
4. `python make_bench_data.py <work> .. ../../production`: `bench_data.json`, `bench_top.webp`, `bench_bottom.webp`
5. `node bench_test.js ../assembly_bench.html ../bench_data.json en,fr,ar`: power-on logic check on 15 sample boards, in each language
