"""Extract board outline bbox and footprints (pads, rotation, side) from the KiCad PCB.
Writes board.json and an overlay check image."""
import json, math, re, sys
from PIL import Image, ImageDraw

pcb, outdir = sys.argv[1], sys.argv[2]
s = open(pcb, encoding="utf8").read()

# ---------------------------------------------------------------- outline bbox
xs, ys = [], []
def add(x, y):
    xs.append(float(x)); ys.append(float(y))

for t, body in re.findall(r'\n\t\((gr_\w+)\b(.*?)\n\t\)', s, re.S):
    if '"Edge.Cuts"' not in body:
        continue
    if t == "gr_line":
        for a, b in re.findall(r'\((?:start|end) ([-\d.]+) ([-\d.]+)\)', body): add(a, b)
    elif t in ("gr_poly", "gr_curve"):
        pts = [(float(a), float(b)) for a, b in re.findall(r'\(xy ([-\d.]+) ([-\d.]+)\)', body)]
        if t == "gr_curve" and len(pts) == 4:
            for k in range(21):
                u = k / 20
                x = sum(c * p[0] for c, p in zip(((1-u)**3, 3*u*(1-u)**2, 3*u*u*(1-u), u**3), pts))
                y = sum(c * p[1] for c, p in zip(((1-u)**3, 3*u*(1-u)**2, 3*u*u*(1-u), u**3), pts))
                add(x, y)
        else:
            for p in pts: add(*p)
bbox = [min(xs), min(ys), max(xs), max(ys)]
print("board bbox mm", [round(v, 2) for v in bbox], "size", round(bbox[2]-bbox[0], 2), round(bbox[3]-bbox[1], 2))

# ---------------------------------------------------------------- footprints
def rot(px, py, deg):
    a = math.radians(deg)
    # KiCad: positive angle = counter-clockwise on screen (y down)
    return px * math.cos(a) + py * math.sin(a), -px * math.sin(a) + py * math.cos(a)

fps = []
for f in s.split('\n\t(footprint ')[1:]:
    lib = f.split('\n', 1)[0].strip().strip('"')
    ref = re.search(r'\(property "Reference" "([^"]+)"', f).group(1)
    val = re.search(r'\(property "Value" "([^"]+)"', f).group(1)
    layer = re.search(r'\(layer "([^"]+)"\)', f).group(1)
    m = re.search(r'\n\t\t\(at ([-\d.]+) ([-\d.]+)(?: ([-\d.]+))?\)', f)
    fx, fy, fr = float(m.group(1)), float(m.group(2)), float(m.group(3) or 0)
    pads = []
    for pm in re.finditer(r'\(pad "([^"]*)" (\w+) (\w+)\s*\(at ([-\d.]+) ([-\d.]+)(?: ([-\d.]+))?\)\s*\(size ([-\d.]+) ([-\d.]+)\)', f):
        num, kind, shape = pm.group(1), pm.group(2), pm.group(3)
        px, py = float(pm.group(4)), float(pm.group(5))
        pr = float(pm.group(6) or fr)
        w, h = float(pm.group(7)), float(pm.group(8))
        dx, dy = rot(px, py, fr)
        net = re.search(r'\(net \d+ "([^"]*)"\)', f[pm.end():pm.end() + 600])
        pads.append(dict(n=num, k=kind, s=shape, x=round(fx + dx, 3), y=round(fy + dy, 3),
                         w=w, h=h, r=pr, net=net.group(1) if net else ""))
    if not pads or ref.startswith("REF") or ref.startswith("#"):
        continue
    # courtyard (local, unrotated footprint coordinates)
    cxs, cys = [], []
    for g in re.finditer(r'\((fp_line|fp_rect|fp_circle|fp_poly|fp_arc)\b(.*?)\(layer "([FB])\.(CrtYd|Fab)"\)', f, re.S):
        body = g.group(2)
        for a, b in re.findall(r'\((?:start|end|mid|xy) ([-\d.]+) ([-\d.]+)\)', body):
            cxs.append(float(a)); cys.append(float(b))
        cm = re.search(r'\(center ([-\d.]+) ([-\d.]+)\)', body); em = re.search(r'\(end ([-\d.]+) ([-\d.]+)\)', body)
        if g.group(1) == "fp_circle" and cm and em:
            r = math.hypot(float(em.group(1)) - float(cm.group(1)), float(em.group(2)) - float(cm.group(2)))
            cxs += [float(cm.group(1)) - r, float(cm.group(1)) + r]; cys += [float(cm.group(2)) - r, float(cm.group(2)) + r]
    cy = [min(cxs), min(cys), max(cxs), max(cys)] if cxs else None
    fps.append(dict(ref=ref, val=val, lib=lib, side="B" if layer == "B.Cu" else "F",
                    x=fx, y=fy, rot=fr, pads=pads, cy=cy))
print("footprints with pads:", len(fps), [f["ref"] for f in fps if f["side"] == "B"])

json.dump(dict(bbox=bbox, fps=fps), open(f"{outdir}/board.json", "w"), indent=0)

# ---------------------------------------------------------------- overlay check on the bare renders
for side, img in (("F", "bare_top.png"), ("B", "bare_bottom.png")):
    im = Image.open(f"{outdir}/{img}").convert("RGBA")
    ib = im.getbbox()
    sx = (ib[2] - ib[0]) / (bbox[2] - bbox[0]); sy = (ib[3] - ib[1]) / (bbox[3] - bbox[1])
    d = ImageDraw.Draw(im)
    for f in fps:
        for p in f["pads"]:
            x = p["x"] if side == "F" else (bbox[0] + bbox[2] - p["x"])   # bottom view is mirrored
            X = ib[0] + (x - bbox[0]) * sx; Y = ib[1] + (p["y"] - bbox[1]) * sy
            col = (255, 0, 255, 255) if p["n"] == "1" else (0, 200, 255, 255)
            d.ellipse([X - 4, Y - 4, X + 4, Y + 4], outline=col, width=2)
    im.thumbnail((900, 900)); im.save(f"{outdir}/check_{side}.png")
    print(side, "scale px/mm", round(sx, 3), round(sy, 3))
