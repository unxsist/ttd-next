"""Stages the brand's and the cards' pictures for the import (game/Tools/Editor/import_ui_brand.py) on the build PC, in
C:\\ttd\\export\\ui: the logo at 1024 wide, the emblem at 256, and each card still cut to 16:10 and scaled to 320 x 200
(Lanczos, a touch of sharpening after the scale). Also a contact sheet of the cards. Runs in C:\\ttd\\ws\\brand\\venv.
  python stage_ui.py brand <logo.png> <emblem_256.png>
  python stage_ui.py cards <stills dir> [<stills dir> ...]     (card_<item>_<year>.png -> Cards/T_Card_<item>_<year>.png)
  python stage_ui.py sheet <out.jpg>"""
import os, sys, glob
from PIL import Image, ImageFilter, ImageDraw

OUT = r"C:\ttd\export\ui"
CW, CH = 320, 200


def safe(item):
    return item.replace(".", "_")


if sys.argv[1] == "brand":
    os.makedirs(OUT, exist_ok=True)
    im = Image.open(sys.argv[2])
    w = 1024
    im.resize((w, round(im.height * w / im.width)), Image.LANCZOS).save(os.path.join(OUT, "T_Logo_Freightbound.png"))
    Image.open(sys.argv[3]).save(os.path.join(OUT, "T_Emblem_Freightbound.png"))
    print("staged logo and emblem")
elif sys.argv[1] == "cards":
    os.makedirs(os.path.join(OUT, "Cards"), exist_ok=True)
    n = 0
    for d in sys.argv[2:]:
        for f in sorted(glob.glob(os.path.join(d, "card_*.png"))):
            stem = os.path.splitext(os.path.basename(f))[0][5:]          # <item>_<year>
            item, year = stem.rsplit("_", 1)
            im = Image.open(f).convert("RGB")
            # centre crop to 16:10
            W, H = im.size
            if W * 10 > H * 16:
                nw = H * 16 // 10; im = im.crop(((W - nw) // 2, 0, (W - nw) // 2 + nw, H))
            else:
                nh = W * 10 // 16; im = im.crop((0, (H - nh) // 2, W, (H - nh) // 2 + nh))
            im = im.resize((CW, CH), Image.LANCZOS).filter(ImageFilter.UnsharpMask(radius=0.8, percent=40, threshold=2))
            im.save(os.path.join(OUT, "Cards", f"T_Card_{safe(item)}_{year}.png"))
            n += 1
    print("staged", n, "cards")
elif sys.argv[1] == "sheet":
    files = sorted(glob.glob(os.path.join(OUT, "Cards", "T_Card_*.png")))
    cols = 6
    rows = (len(files) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (CW + 8) + 8, rows * (CH + 26) + 8), (18, 22, 28))
    dr = ImageDraw.Draw(sheet)
    for i, f in enumerate(files):
        x, y = 8 + (i % cols) * (CW + 8), 8 + (i // cols) * (CH + 26)
        sheet.paste(Image.open(f), (x, y))
        dr.text((x + 2, y + CH + 5), os.path.basename(f)[7:-4], fill=(210, 214, 220))
    sheet.save(sys.argv[2], quality=84)
    print("sheet", len(files), sys.argv[2])
elif sys.argv[1] == "jpg":
    # a still as a JPEG for review: stage_ui.py jpg <in.png> <out.jpg> [x y w h] [width]
    im = Image.open(sys.argv[2]).convert("RGB")
    if len(sys.argv) >= 8:
        x, y, w, h = map(int, sys.argv[4:8]); im = im.crop((x, y, x + w, y + h))
    if len(sys.argv) >= 9:
        nw = int(sys.argv[8]); im = im.resize((nw, round(im.height * nw / im.width)), Image.LANCZOS)
    im.save(sys.argv[3], quality=88)
    print("jpg", im.size, sys.argv[3])
