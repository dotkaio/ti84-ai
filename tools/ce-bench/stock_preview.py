"""Encode a fresh XIAO JPEG and its stock TI-84 Plus CE camera viewer."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont, ImageOps, ImageStat
from tivars import TI_84PCE, TIPicture, TIProgram
from tivars.types.picture import RGBPalette


def preview_frame(image):
    size = (266, 165)
    frame = ImageOps.fit(image.convert("RGB"), size, Image.Resampling.LANCZOS)
    y, cb, cr = frame.convert("YCbCr").split()
    # A dim sheet under colored lighting often has a uniform pink or purple
    # cast. Center mild chroma bias before the TI's coarse palette sees it.
    cb_mid, cr_mid = ImageStat.Stat(cb).median[0], ImageStat.Stat(cr).median[0]
    if max(abs(cb_mid - 128), abs(cr_mid - 128)) <= 28:
        cb = cb.point(lambda v: v + 128 - cb_mid)
        cr = cr.point(lambda v: v + 128 - cr_mid)
    background = y.filter(ImageFilter.GaussianBlur(5))
    detail = ImageChops.subtract(y, background, scale=1, offset=128)
    low, high = y.getextrema()
    if high - low >= 24:
        y = Image.blend(y, ImageOps.autocontrast(y, cutoff=(1, 1)), 0.75)
    y = ImageChops.add(y, detail.point(lambda p: 128 + 3 * (p - 128)), offset=-128)
    return Image.merge("YCbCr", (y, cb, cr)).convert("RGB")


def palette_indices(frame, colors):
    palette = Image.new("P", (1, 1))
    palette.putpalette([v for color in colors for v in color])
    color = frame.quantize(palette=palette, dither=Image.Dither.FLOYDSTEINBERG)
    # Keep colored error-diffusion speckles off low-chroma paper.
    gray_slots = [3, 15, 14, 13, 12, 11]
    neutral = Image.new("P", (1, 1))
    neutral.putpalette([v for i in gray_slots for v in colors[i]])
    gray = frame.convert("L").convert("RGB").quantize(
        palette=neutral, dither=Image.Dither.FLOYDSTEINBERG
    )
    indices = bytearray(color.tobytes())
    red, green, blue = frame.split()
    strongest = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    weakest = ImageChops.darker(ImageChops.darker(red, green), blue)
    chroma = ImageChops.subtract(strongest, weakest)
    for i, (spread, shade) in enumerate(zip(chroma.tobytes(), gray.tobytes())):
        if spread < 42:
            indices[i] = gray_slots[shade]
        elif indices[i] == 0:
            indices[i] = 11
    return indices


def add_controls(indices, size):
    # Draw directly in palette indices for sharp, consistently visible hints.
    picture = Image.frombytes("P", size, bytes(indices))
    draw = ImageDraw.Draw(picture)
    draw.fontmode = "1"
    font = ImageFont.load_default(size=11)
    left, top = 0, size[1] - 18
    black, white = 3, 11
    draw.rectangle((left, top, size[0] - 1, size[1] - 1), fill=black)
    for x, key, action in [(8, "ENTER", "Solve"), (140, "CLEAR", "Back")]:
        draw.rectangle((x, top + 2, x + 38, top + 15), fill=white)
        draw.text((x + 19, top + 9), key, font=font, fill=black, anchor="mm")
        draw.text((x + 44, top + 9), action, font=font, fill=white, anchor="lm")
    return picture.tobytes()


def encode_frame(jpeg, slot, dest):
    with Image.open(jpeg) as image:
        if image.format != "JPEG":
            raise ValueError("Expected a camera JPEG")
        frame = preview_frame(image)
    opaque = add_controls(palette_indices(frame, RGBPalette.palette), frame.size)
    if not all(1 <= index <= 15 for index in opaque):
        raise ValueError("Frame exceeds the opaque calculator palette")
    pic = TIPicture(name=f"Pic{slot}", archived=True)
    pic.data = bytes((a << 4) | b for a, b in zip(opaque[::2], opaque[1::2]))
    pic.save(str(dest), model=TI_84PCE)


def viewer_source(slot):
    # Align the draw with a clock tick. startTmr is second-resolution, so an
    # unsynchronized ten-tick interval could otherwise lose nearly a second.
    # Only Ans holds session state; named user variables are left alone.
    return "\n".join([
        "startTmr", "Repeat startTmr>Ans", "End",
        f"RecallPic Pic{slot}", "DispGraph", "{startTmr,0}",
        "Lbl LP", "{Ans(1),getKey}",
        "If checkTmr(Ans(1))>9", "Goto EX",
        "If Ans(2)=45", "Goto EX", "If Ans(2)=105", "Goto OK", "Goto LP",
        "Lbl EX", "ClrHome", "prgmAI84", "Return",
        "Lbl OK", "ClrHome", 'Disp ' + ','.join(['" "'] * 8),
        'Output(1,1,"AI84 LINK REQUEST")', 'Output(3,1,"Sending photo to AI...")',
        'Output(6,1,"84.8484.8484.84")', 'Output(7,9,"8")', "Stop",
    ])


def build_viewer(slot, name, dest):
    program = TIProgram(name=name, archived=False)
    program.load_string(viewer_source(slot), model=TI_84PCE)
    program.save(str(dest), model=TI_84PCE)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("slot", type=int, choices=range(10))
    parser.add_argument("jpeg", type=Path)
    parser.add_argument("picture", type=Path)
    parser.add_argument("--viewer", type=Path)
    args = parser.parse_args()
    encode_frame(args.jpeg, args.slot, args.picture)
    if args.viewer:
        build_viewer(args.slot, args.viewer.stem, args.viewer)
