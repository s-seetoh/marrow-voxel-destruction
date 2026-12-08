"""Turn the PNG frames written by `marrow --demo <name> <dir>` into a README GIF.

Usage: python tools/make_gif.py <frame dir> <out.gif> [width]

Frames are scaled to `width` (default 640) and share one palette built from a sample of them, so colours
don't flicker from frame to frame. The demo saves every third 60 Hz frame, so the GIF plays at 20 fps.
"""
import os
import sys

from PIL import Image

FRAME_MS = 50  # 20 fps
COLOURS = 128


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    width = int(sys.argv[3]) if len(sys.argv) > 3 else 640

    names = sorted(f for f in os.listdir(src) if f.endswith(".png"))
    if not names:
        sys.exit(f"No PNG frames in {src}")
    frames = []
    for name in names:
        img = Image.open(os.path.join(src, name)).convert("RGB")
        frames.append(img.resize((width, round(img.height * width / img.width)), Image.LANCZOS))

    # One palette for the whole clip, from every eighth frame stacked into a strip.
    sample = frames[::8]
    strip = Image.new("RGB", (width, frames[0].height * len(sample)))
    for i, f in enumerate(sample):
        strip.paste(f, (0, i * f.height))
    palette = strip.quantize(colors=COLOURS, method=Image.Quantize.MEDIANCUT)

    quantized = [f.quantize(palette=palette, dither=Image.Dither.FLOYDSTEINBERG) for f in frames]
    quantized[0].save(out, save_all=True, append_images=quantized[1:], duration=FRAME_MS, loop=0, optimize=True)
    print(f"{out}: {len(frames)} frames, {os.path.getsize(out) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
