"""Fit mm -> pixel mapping (sx, sy, ox, oy) of the bare renders by matching pad centres to gold pixels."""
import json, sys
from PIL import Image, ImageDraw

d = sys.argv[1]
B = json.load(open(f"{d}/board.json"))
bbox = B["bbox"]
res = {}
for side, img in (("F", "bare_top.png"), ("B", "bare_bottom.png")):
    im = Image.open(f"{d}/{img}").convert("RGB")
    W, H = im.size
    px = im.load()
    gold = [[False] * H for _ in range(W)]
    for x in range(0, W):
        for y in range(0, H):
            r, g, b = px[x, y]
            gold[x][y] = r > 150 and g > 120 and b < 110 and r - b > 80   # pad gold / tin
    # pad centres visible on this side: THT on both, SMD only on its own side
    pts = []
    for f in B["fps"]:
        for p in f["pads"]:
            if p["k"] == "thru_hole" or f["side"] == side:
                x = p["x"] if side == "F" else (bbox[0] + bbox[2] - p["x"])
                pts.append((x, p["y"]))
    def score(sx, sy, ox, oy):
        n = 0
        for x, y in pts:
            X = int(ox + (x - bbox[0]) * sx); Y = int(oy + (y - bbox[1]) * sy)
            if 0 <= X < W and 0 <= Y < H and gold[X][Y]:
                n += 1
        return n
    ib = im.convert("RGBA").getbbox() if False else Image.open(f"{d}/{img}").getbbox()
    best = (0, None)
    # coarse search around the bbox-based guess
    s0 = (ib[2] - ib[0]) / (bbox[2] - bbox[0])
    for sx in [s0 - 0.6 + i * 0.05 for i in range(25)]:
        for sy in [sx]:
            for ox in range(ib[0] - 40, ib[0] + 41, 4):
                for oy in range(ib[1] - 40, ib[1] + 41, 4):
                    sc = score(sx, sy, ox, oy)
                    if sc > best[0]: best = (sc, (sx, sy, ox, oy))
    # refine
    sc, (sx, sy, ox, oy) = best
    for step in (0.02, 0.01, 0.005):
        improved = True
        while improved:
            improved = False
            for dsx, dsy, dox, doy in ((step, 0, 0, 0), (-step, 0, 0, 0), (0, step, 0, 0), (0, -step, 0, 0),
                                       (0, 0, 1, 0), (0, 0, -1, 0), (0, 0, 0, 1), (0, 0, 0, -1)):
                c = score(sx + dsx, sy + dsy, ox + dox, oy + doy)
                if c > sc:
                    sc, sx, sy, ox, oy = c, sx + dsx, sy + dsy, ox + dox, oy + doy; improved = True
    res[side] = dict(sx=sx, sy=sy, ox=ox, oy=oy, hits=sc, of=len(pts))
    print(side, res[side])
    # check image
    im2 = im.copy(); dr = ImageDraw.Draw(im2)
    for x, y in pts:
        X = ox + (x - bbox[0]) * sx; Y = oy + (y - bbox[1]) * sy
        dr.ellipse([X - 5, Y - 5, X + 5, Y + 5], outline=(255, 0, 255), width=2)
    im2.crop((0, 900, 1000, 1500)).save(f"{d}/cal_{side}.png")
json.dump(res, open(f"{d}/calib.json", "w"), indent=1)
