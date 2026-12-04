"""Draws ui/assets/card-shadow.png, the soft shadow under raised artwork.

A nine-slice image for `BorderImage`: the card is the 80 px square in the
middle, 60 px in from every side, and `CardShadow.qml` stretches only the
centre, so the falloff around the edges keeps its size on a card of any size.
Two layers, as a close, faint contact shadow and a wide one set low:
  0 2px 6px at 8%, and 0 16px 34px with a -16 px spread at 45%.
Both are drawn at full strength in a neutral ink; the item sets the opacity
per theme.

  python scripts/card-shadow.py
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

SIZE = 200
INSET = 60
RADIUS = 10
INK = (16, 24, 40)


def layer(offset_y: int, spread: int, blur: float, strength: float) -> Image.Image:
    mask = Image.new("L", (SIZE, SIZE), 0)
    box = (INSET - spread, INSET - spread + offset_y, SIZE - INSET + spread, SIZE - INSET + spread + offset_y)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius=max(0, RADIUS + spread), fill=round(255 * strength))
    # CSS blur radius is twice the Gaussian's standard deviation.
    return mask.filter(ImageFilter.GaussianBlur(blur / 2))


def main() -> None:
    contact = layer(offset_y=2, spread=0, blur=6, strength=0.08)
    wide = layer(offset_y=16, spread=-16, blur=34, strength=0.45)
    alpha = Image.new("L", (SIZE, SIZE), 0)
    for source in (contact, wide):
        alpha = _over(alpha, source)
    image = Image.new("RGBA", (SIZE, SIZE), INK + (0,))
    image.putalpha(alpha)
    target = Path(__file__).resolve().parent.parent / "ui" / "assets" / "card-shadow.png"
    image.save(target, optimize=True)
    print(target)


def _over(base: Image.Image, top: Image.Image) -> Image.Image:
    """Stacks two alpha masks as one layer over another: a + b - ab."""
    a = base.load()
    b = top.load()
    out = Image.new("L", base.size, 0)
    o = out.load()
    for y in range(base.size[1]):
        for x in range(base.size[0]):
            p, q = a[x, y] / 255, b[x, y] / 255
            o[x, y] = round((p + q - p * q) * 255)
    return out


if __name__ == "__main__":
    main()
