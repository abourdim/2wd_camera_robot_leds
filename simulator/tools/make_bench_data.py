"""Build the assembly bench data (bench_data.json) and the two bare-board pictures."""
import csv, json, math, sys, pathlib
from PIL import Image

S = pathlib.Path(sys.argv[1])          # scratchpad/bare
OUT = pathlib.Path(sys.argv[2])        # output folder
PROD = pathlib.Path(sys.argv[3])       # project production/ folder
OUT.mkdir(parents=True, exist_ok=True)
B = json.load(open(S / "board.json"))
cal = json.load(open(S / "calib.json"))
bx0, by0, bx1, by1 = B["bbox"]
BW, BH = bx1 - bx0, by1 - by0

# ---------------------------------------------------------------- pictures, cropped so the image = the board bbox
for side, name in (("F", "bare_top.png"), ("B", "bare_bottom.png")):
    c = cal[side]
    im = Image.open(S / name).convert("RGBA")
    ox, oy = c["ox"] - 2, c["oy"] - 2
    box = (round(ox), round(oy), round(ox + BW * c["sx"]), round(oy + BH * c["sy"]))
    crop = im.crop(box).resize((1100, round(1100 * BH / BW)), Image.LANCZOS)
    crop.save(OUT / f"bench_{'top' if side == 'F' else 'bottom'}.webp", "WEBP", quality=82, method=6)
    print(side, crop.size, (OUT / f"bench_{'top' if side == 'F' else 'bottom'}.webp").stat().st_size)

# ---------------------------------------------------------------- BOM -> part kinds
bom = list(csv.DictReader(open(PROD / "bom.csv", encoding="utf-8-sig")))
fp_of = {}
for row in bom:
    for ref in [r.strip() for r in row["Designator"].split(",")]:
        fp_of[ref] = (row["Footprint"], row["Value"])

def slot_class(fp):
    f = fp.lower()
    if f == "0805": return "p0805"
    if f.startswith("led_d3.0mm"): return "led3"
    if "tx1812" in f: return "rgb"
    if f.startswith("cp_elec"): return "ecap"
    if f in ("so-8",) or f.startswith("soic-8"): return "so8"
    if f.startswith("soic-16"): return "soic16"
    if f.startswith("sot-23"): return "sot23"
    if "terminalblock" in f: return "term"
    if "usb_c" in f: return "usbc"
    if "jst" in f: return "jst"
    if "sj_" in f or "solderjumper" in f: return "jp"
    if "buzzer" in f: return "buzzer"
    if "omron" in f: return "tact"
    if "ds037" in f: return "micro"
    if "sk12d07" in f: return "slide"
    if "oled" in f: return "oled"
    if "esp32" in f: return "esp32"
    raise SystemExit("unknown footprint " + fp)

RES_CODE = {"330": "331", "5.1K": "512", "10K": "103", "1K": "102", "2.4K": "242"}
RES_OHM = {"330": 330, "5.1K": 5100, "10K": 10000, "1K": 1000, "2.4K": 2400}

# part types the children pick from the tray (one per BOM value)
parts = {}
def part(key, **kw):
    parts[key] = dict(key=key, **kw)

for row in bom:
    refs = [r.strip() for r in row["Designator"].split(",")]
    fp, val = row["Footprint"], row["Value"]
    cls = slot_class(fp)
    if cls == "p0805":
        if refs[0].startswith("R"):
            part("R" + val, kind="res", cls="p0805", label=f"Resistor {val.replace('K', ' k')}Ω".replace("330Ω", "330 Ω"),
                 mark=RES_CODE[val], ohm=RES_OHM[val], polar=0)
        elif refs[0].startswith("C"):
            part("C" + val, kind="cap", cls="p0805", label=f"Capacitor {val.replace('uF', ' µF').replace('nF', ' nF').replace(' 10V', '')}", polar=0)
        else:
            part("LED" + val, kind="led0805", cls="p0805", label=f"LED 0805 {val.lower()}", color=val.lower(), polar=2)
    elif cls == "led3":
        col = "yellow" if "Yellow" in fp else "green"
        part("LED3" + col, kind="led3", cls="led3", label=f"LED 3 mm {col}", color=col, polar=2)
    elif cls == "rgb":
        part("TX1812", kind="rgb", cls="rgb", label="RGB LED TX1812 (NeoPixel)", polar=4)
    elif cls == "ecap":
        part("C470u", kind="ecap", cls="ecap", label="Electrolytic 470 µF 10 V", polar=2)
    elif cls == "so8":
        if val.startswith("TP4056"):
            part("TP4056", kind="ic", cls="so8", label="TP4056 charger (ESOP-8)", chip="TP4056", polar=2)
        else:
            part("L9110", kind="ic", cls="so8", label="L9110 motor driver (SO-8)", chip="L9110", polar=2)
    elif cls == "soic16":
        part("PCF8574A", kind="ic", cls="soic16", label="PCF8574A expander (SOIC-16)", chip="PCF8574A", polar=2)
    elif cls == "sot23":
        part("AP2112K", kind="ic", cls="sot23", label="AP2112K-3.3 regulator (SOT-23-5)", chip="AP2112", polar=2)
    elif cls == "term":
        part("TERM", kind="term", cls="term", label="Screw terminal, 2 pins", polar=0)
    elif cls == "usbc":
        part("USBC", kind="usbc", cls="usbc", label="USB-C socket (power)", polar=0)
    elif cls == "jst":
        part("JST", kind="jst", cls="jst", label="JST-PH battery socket", polar=0)
    elif cls == "buzzer":
        part("BUZZER", kind="buzzer", cls="buzzer", label="Buzzer 12 mm", polar=0)
    elif cls == "tact":
        part("TACT", kind="tact", cls="tact", label="Push button (BOOT)", polar=0)
    elif cls == "micro":
        part("MICRO", kind="micro", cls="micro", label="Micro switch (bumper)", polar=0)
    elif cls == "slide":
        part("SLIDE", kind="slide", cls="slide", label="Power switch", polar=0)
    elif cls == "oled":
        part("OLED", kind="oled", cls="oled", label="OLED 0.96\" module", polar=2)
    elif cls == "esp32":
        part("ESP32CAM", kind="esp32", cls="esp32", label="ESP32-CAM module", polar=2)

def correct_part(ref):
    fp, val = fp_of[ref]
    cls = slot_class(fp)
    if cls == "p0805":
        return ("R" if ref.startswith("R") else "C" if ref.startswith("C") else "LED") + val
    if cls == "led3": return "LED3" + ("yellow" if "Yellow" in fp else "green")
    return {"rgb": "TX1812", "ecap": "C470u", "soic16": "PCF8574A", "sot23": "AP2112K", "term": "TERM",
            "usbc": "USBC", "jst": "JST", "buzzer": "BUZZER", "tact": "TACT", "micro": "MICRO",
            "slide": "SLIDE", "oled": "OLED", "esp32": "ESP32CAM", "jp": None,
            "so8": "TP4056" if val.startswith("TP4056") else "L9110"}[cls]

# ---------------------------------------------------------------- slots (footprints on the board)
def rot(px, py, deg):
    a = math.radians(deg)
    return px * math.cos(a) + py * math.sin(a), -px * math.sin(a) + py * math.cos(a)

slots = []
missing = []
for f in B["fps"]:
    ref = f["ref"].upper()          # the PCB writes "bz1", the BOM "BZ1"
    if ref not in fp_of:
        missing.append(ref)
        continue
    cls = slot_class(fp_of[ref][0])
    # pads in the footprint's own frame (unrotated), for drawing the part body
    local = []
    for p in f["pads"]:
        dx, dy = p["x"] - f["x"], p["y"] - f["y"]
        lx, ly = rot(dx, dy, -f["rot"])
        pr = (p["r"] - f["rot"]) % 180
        w, h = (p["w"], p["h"]) if abs(pr) < 1 or abs(pr - 180) < 1 else (p["h"], p["w"])
        local.append(dict(n=p["n"], x=round(lx, 3), y=round(ly, 3), w=w, h=h))
    xs = [q["x"] - q["w"] / 2 for q in local] + [q["x"] + q["w"] / 2 for q in local]
    ys = [q["y"] - q["h"] / 2 for q in local] + [q["y"] + q["h"] / 2 for q in local]
    p1 = next((q for q in local if q["n"] in ("1", "A")), local[0])
    padbox = [min(xs), min(ys), max(xs), max(ys)]
    cy = f.get("cy") or padbox
    # courtyard of the footprint, but never smaller than the pads + 0.4 mm
    cy = [min(cy[0], padbox[0] - .4), min(cy[1], padbox[1] - .4), max(cy[2], padbox[2] + .4), max(cy[3], padbox[3] + .4)]
    slots.append(dict(ref=ref, cls=cls, side=f["side"], x=f["x"], y=f["y"], rot=f["rot"],
                      box=[round(v, 3) for v in padbox], cy=[round(v, 3) for v in cy],
                      p1=[p1["x"], p1["y"]], pads=local, ok=correct_part(ref),
                      nets={p["n"]: p["net"] for p in f["pads"]}))
print("slots", len(slots), "| PCB footprints without a BOM line:", missing)

# ---------------------------------------------------------------- circuit facts for the power-on simulation
by_ref = {s["ref"]: s for s in slots}
def nets(ref): return set(by_ref[ref]["nets"].values())
leds = {}
for s in slots:
    if s["cls"] in ("led3",) or (s["cls"] == "p0805" and s["ref"].startswith("D")):
        k_net = next((n for n in nets(s["ref"]) if n.endswith("-K)") or n.endswith("-A)")), None)
        res = [r["ref"] for r in slots if r["ref"].startswith("R") and r["ref"] != s["ref"] and (nets(r["ref"]) & nets(s["ref"]) - {"3V3", "GND", "+5V", "VCC", ""})]
        drive = None
        if res:
            other = nets(res[0]) - nets(s["ref"])
            drive = next(iter(other), None)
        leds[s["ref"]] = dict(res=res[0] if res else None, drive=drive)
chain, cur = [], "esp32_io_04"
for _ in range(4):
    nxt = next((s["ref"] for s in slots if s["cls"] == "rgb" and s["nets"].get("4") == cur), None)
    if not nxt: break
    chain.append(nxt)
    cur = by_ref[nxt]["nets"].get("2")
print("neopixel chain", chain)
yellow = sorted([r for r, v in leds.items() if (v["drive"] or "").startswith("pcf_p")], key=lambda r: leds[r]["drive"])
green = sorted([r for r, v in leds.items() if (v["drive"] or "").startswith("pcf2_p")], key=lambda r: leds[r]["drive"])
print("yellow order", yellow, "green order", green)
print("charge LEDs", {r: leds[r] for r in ("D13", "D15")})

for s in slots:   # nets are only needed above
    s.pop("nets")

data = dict(bbox=B["bbox"], parts=list(parts.values()), slots=slots,
            circuit=dict(leds={k: v["res"] for k, v in leds.items()}, chain=chain, yellow=yellow, green=green))
txt = json.dumps(data, separators=(",", ":"))
(OUT / "bench_data.json").write_text(txt, encoding="utf8")
# also embed it in the page, so it works when opened from disk (file://)
page = OUT / "assembly_bench.html"
if page.exists():
    h = page.read_text(encoding="utf8")
    a, b = h.index("/*BENCH_DATA*/") + len("/*BENCH_DATA*/"), h.index("/*END_BENCH_DATA*/")
    page.write_text(h[:a] + txt + h[b:], encoding="utf8", newline="\n")
    print("embedded in", page.name)
print("data", len(txt), "bytes;", len(parts), "part types")
