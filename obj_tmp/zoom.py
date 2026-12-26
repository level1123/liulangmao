from PIL import Image
items = [
    ("p0_dash", 1436, 77, 130, "dashboard: line-cat 80"),
    ("p2_cats", 1465, 118, 110, "cats: doodle 50"),
    ("p3_records", 1346, 855, 340, "records: snuggle 230"),
    ("p4_alerts", 1042, 230, 120, "alerts: sleeping 70"),
    ("p1_points", 1451, 880, 110, "points: paw 50"),
]
tiles = []
for name, cx, cy, box, label in items:
    im = Image.open(f"obj_tmp/{name}.png").convert("RGB")
    half = box // 2
    crop = im.crop((max(0, cx - half), max(0, cy - half), min(im.width, cx + half), min(im.height, cy + half)))
    crop = crop.resize((crop.width * 3, crop.height * 3), Image.LANCZOS)
    tiles.append((label, crop))
    print(label, crop.size)
W = sum(t[1].width for t in tiles) + 10 * (len(tiles) + 1)
H = max(t[1].height for t in tiles) + 20
sheet = Image.new("RGB", (W, H), (255, 255, 255))
x = 10
for label, t in tiles:
    sheet.paste(t, (x, 10))
    x += t.width + 10
sheet.save("obj_tmp/zoom.png")
print("saved", sheet.size)