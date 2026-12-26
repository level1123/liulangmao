from PIL import Image

# 把每个抠图放在浅灰底上放大，检查主体是否干净
names = ["deco_01", "deco_02", "deco_03", "deco_04", "deco_05", "deco_06", "deco_07", "deco_08"]
tiles = []
for n in names:
    im = Image.open(f"data/图片/图案元素/抠图/{n}.png").convert("RGBA")
    bg = Image.new("RGBA", im.size, (235, 235, 235, 255))
    bg.alpha_composite(im)
    tiles.append((n, bg.convert("RGB")))
maxh = 220
scaled = []
for n, t in tiles:
    s = maxh / t.height
    scaled.append((n, t.resize((max(1, int(t.width * s)), maxh), Image.LANCZOS)))
W = sum(t.width for _, t in scaled) + 10 * (len(scaled) + 1)
sheet = Image.new("RGB", (W, maxh + 20), (255, 255, 255))
x = 10
for n, t in scaled:
    sheet.paste(t, (x, 10))
    x += t.width + 10
sheet.save("obj_tmp/assets.png")
print("saved", sheet.size, [n for n, _ in scaled])