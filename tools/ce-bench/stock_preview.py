"""Encode a live XIAO JPEG as an opaque TI color picture in the CE archive."""
import argparse
from pathlib import Path
from PIL import Image, ImageChops, ImageFilter, ImageOps
from tivars import TI_84PCE, TIPicture, TIProgram
from tivars.types.picture import RGBPalette


def preview_frame(image):
    size = (266, 165)
    frame = ImageOps.contain(image.convert("RGB"), size, Image.Resampling.LANCZOS)
    y, cb, cr = frame.convert("YCbCr").split()
    # Lift dim paper and compensate for the uneven lighting of close-up pages.
    # Limit local gain so blank or noisy frames remain stable.
    background = y.filter(ImageFilter.GaussianBlur(7))
    detail = ImageChops.subtract(y, background, scale=1, offset=128)
    low, high = y.getextrema()
    if high - low >= 24:
        tone = ImageOps.autocontrast(y, cutoff=(1, 1))
        y = Image.blend(y, tone, 0.8)
    y = ImageChops.add(y, detail.point(lambda p: 128 + 3 * (p - 128)), offset=-128)
    enhanced = Image.merge("YCbCr", (y, cb, cr)).convert("RGB")
    return ImageOps.pad(enhanced, size, color="black", method=Image.Resampling.NEAREST)


def palette_indices(frame, colors):
    palette = Image.new("P", (1, 1))
    palette.putpalette([v for color in colors for v in color])
    color = frame.quantize(palette=palette, dither=Image.Dither.FLOYDSTEINBERG)
    # Diffusing RGB errors into a saturated TI color puts colored speckles on
    # paper. Dither low-chroma pixels using just the opaque neutral entries.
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


def encode_frame(jpeg, slot, dest):
    with Image.open(jpeg) as image:
        if image.format != "JPEG":
            raise ValueError("Expected a camera JPEG")
        frame = preview_frame(image)
    opaque = palette_indices(frame, RGBPalette.palette)
    if not all(1 <= index <= 15 for index in opaque):
        raise ValueError("Frame exceeds the opaque calculator palette")
    pic = TIPicture(name=f"Pic{slot}", archived=True)
    pic.data = bytes((a << 4) | b for a, b in zip(opaque[::2], opaque[1::2]))
    pic.save(str(dest), model=TI_84PCE)


def handoff(label, column, message):
    return ["Lbl " + label, "ClrHome", 'Disp ' + ','.join(['" "'] * 8),
            'Output(1,1,"AI84 LINK REQUEST")', f'Output(2,1,"{message}")',
            'Output(6,1,"84.8484.8484.84")', f'Output(7,{column},"8")', "Stop"]


def build_viewer(slot, name, dest):
    draw = [f"RecallPic Pic{slot}", "TextColor(BLACK)",
            'Text(4,4,"ENTER capture   CLEAR cancel")', "DispGraph"]
    poll = ["getKey", "If Ans=105", "Goto OK", "If Ans=45", "Goto NO"]
    lines = ["If Ans=2", "Goto HD", "If Ans=1", "Goto B"]
    for label, following in [("A", "NX"), ("B", "NY")]:
        lines += ["Lbl " + label, *draw]
        # Poll through an odd clock second and into the following even second.
        # startTmr is available on the original CE and needs no scratch variable.
        for suffix, condition in [("0", "=0"), ("1", ">0")]:
            target = label + suffix
            lines += ["Lbl " + target, *poll, "If fPart(startTmr/2)" + condition,
                      "Goto " + target]
        lines += ["Goto " + following]
    # Give the final image the same physical shutter controls as earlier frames,
    # then use an OS menu so either the keypad or USB can confirm the held shot.
    lines += ["Lbl HD", *draw]
    for label, condition in [("H0", "=0"), ("H1", ">0")]:
        lines += ["Lbl " + label, *poll, "If fPart(startTmr/2)" + condition, "Goto " + label]
    lines += ['Menu("SAVE CAMERA FRAME","Save frame",OK,"Cancel",NO)']
    lines += handoff("NX", 8, "Live camera")
    lines += handoff("NY", 11, "Live camera")
    lines += handoff("OK", 9, "Capture frame")
    lines += handoff("NO", 10, "Cancel camera")
    p = TIProgram(name=name, archived=False)
    p.load_string("\n".join(lines), model=TI_84PCE)
    p.save(str(dest), model=TI_84PCE)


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
