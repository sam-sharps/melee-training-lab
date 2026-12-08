# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow>=10", "resvg-py>=0.2"]
# ///
"""Rebuild the GameCube sprites and shortcut icons with uv run tools/render_controller_art.py."""

from copy import deepcopy
from io import BytesIO
from pathlib import Path
import xml.etree.ElementTree as ET

from PIL import Image
from resvg_py import svg_to_bytes

ART = Path(__file__).resolve().parents[1] / "assets" / "gamecube"
WIDTHS = (48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208)
BASE_WIDTH, BASE_HEIGHT = 482, 370
CAPS = {"main-cap": (110, 116, 56), "c-cap": (335, 230, 42)}


def render(root, layer, view, *, held=False):
    svg = deepcopy(root)
    for element in list(svg):
        name = element.get("id")
        if (layer and name != layer) or (not layer and name in (*CAPS, "labels")):
            svg.remove(element)
    if held:
        svg.find(".//*[@id='shoulder-labels']").set("fill", "#172635")
    x, y, w, h = view
    svg.attrib.update(width=str(w), height=str(h), viewBox=f"{x} {y} {w} {h}")
    png = svg_to_bytes(svg_string=ET.tostring(svg, encoding="unicode"), zoom=3)
    return Image.open(BytesIO(png)).convert("RGBA")


def render_shortcuts():
    png = svg_to_bytes(svg_string=(ART / "shortcuts.svg").read_text(encoding="utf-8"))
    strip = Image.open(BytesIO(png)).convert("RGBA")
    side = strip.height
    for i, name in enumerate(("left", "right", "up", "down", "start")):
        tile = strip.crop((i * side, 0, (i + 1) * side, side))
        icon = tile.resize((21, 21), Image.Resampling.LANCZOS)
        alpha = icon.getchannel("A")
        # Keep smooth edges against the light toolbar even on single-alpha-bit Tk GIFs.
        matte = Image.new("RGB", icon.size, "#f4f6f6")
        matte.paste(icon, mask=alpha)
        gif = matte.quantize(colors=255)
        gif.paste(255, mask=alpha.point(lambda a: 255 if a < 20 else 0))
        gif.save(ART / f"shortcut-{name}.gif", transparency=255, optimize=False)


def main():
    ET.register_namespace("", "http://www.w3.org/2000/svg")
    source = ET.parse(ART / "controller.svg").getroot()
    shell = render(source, None, (40, 36, BASE_WIDTH, BASE_HEIGHT))
    caps = [render(source, name, (x, y, d, d)) for name, (x, y, d) in CAPS.items()]
    labels = [render(source, "labels", (40, 36, BASE_WIDTH, BASE_HEIGHT), held=held) for held in (False, True)]
    largest = WIDTHS[-1]
    atlas = Image.new("RGBA", (largest * 3 + 2 + sum(round(largest * d / BASE_WIDTH) + 1 for _, _, d in CAPS.values()),
                               sum(round(w * BASE_HEIGHT / BASE_WIDTH) + 2 for w in WIDTHS)))
    top = 0
    for width in WIDTHS:
        height = round(width * BASE_HEIGHT / BASE_WIDTH)
        atlas.paste(shell.resize((width, height), Image.Resampling.LANCZOS), (0, top))
        left = width + 1
        for cap, (_, _, diameter) in zip(caps, CAPS.values()):
            size = round(width * diameter / BASE_WIDTH)
            atlas.paste(cap.resize((size, size), Image.Resampling.LANCZOS), (left, top))
            left += size + 1
        for marks in labels:
            atlas.paste(marks.resize((width, height), Image.Resampling.LANCZOS), (left, top))
            left += width + 1
        top += height + 2
    atlas.save(ART / "controller.png", optimize=True)

    # The Windows build loads the truecolor PNG. Older Tk can read a
    # transparent GIF with the identical cell geometry.
    gif = atlas.convert("RGB").quantize(colors=255)
    gif.paste(255, (0, 0), atlas.getchannel("A").point(lambda a: 255 if a < 110 else 0))
    gif.save(ART / "controller-legacy.gif", transparency=255, optimize=False)
    render_shortcuts()


if __name__ == "__main__":
    main()
