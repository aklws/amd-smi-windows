"""Render amd-smi terminal frames into an animated GIF for the README.

Usage: python tools/gen_gif.py [path-to-amd-smi.exe]
Runs amd-smi with a few live samples, renders them with a monospace font on a
dark terminal background and writes screenshot.gif next to the README.
"""
import subprocess, sys
from PIL import Image, ImageDraw, ImageFont

FONT_REG = r"C:\Windows\Fonts\consola.ttf"
FONT_BOLD = r"C:\Windows\Fonts\consolab.ttf"
FONT_SIZE = 15
LINE_H = 19
PAD_X, PAD_Y = 14, 12

BG = (18, 18, 22)
FG = (218, 220, 226)
DIM = (104, 108, 118)
ACCENT = (106, 200, 250)

BIN = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files\AMD\ROCm\7.2\bin\amd-smi.exe"


def collect_frames(n=6, width=90):
    """Run amd-smi -i 700 -n N and split the output into per-refresh frames."""
    out = subprocess.run(
        [BIN, "-width", str(width), "-i", "700", "-n", str(n)],
        capture_output=True, text=True, encoding="utf-8", errors="replace",
    )
    lines = out.stdout.replace("\r", "").split("\n")
    # frames start with a top rule line; the rule is duplicated between frames
    # (last rule of frame N and first rule of frame N+1), so split on the rule
    # that is followed by the "AMD-SMI" title line
    starts = [i for i, l in enumerate(lines)
              if l.startswith("+") and i + 1 < len(lines) and "AMD-SMI" in lines[i + 1]]
    frames = []
    for k, s in enumerate(starts):
        e = starts[k + 1] if k + 1 < len(starts) else len(lines)
        frames.append(lines[s:e])
    return [[l.rstrip() for l in f] for f in frames if f]


def render(frame, font, bold):
    maxw = max((max((len(l) for l in frame), default=1), 1))
    w = int(maxw * font.getlength("M")) + PAD_X * 2
    h = len(frame) * LINE_H + PAD_Y * 2
    img = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(img)
    for row, line in enumerate(frame):
        x = PAD_X
        y = PAD_Y + row * LINE_H
        is_title = row == 1 and "AMD-SMI" in line
        for ch in line:
            if is_title:
                f, col = bold, ACCENT
            elif ch in "|+= ":
                f, col = font, DIM
            else:
                f, col = font, FG
            d.text((x, y), ch, font=f, fill=col)
            x += font.getlength(ch)
    return img


def main():
    frames = collect_frames(6, 90)
    print(f"collected {len(frames)} frames")
    font = ImageFont.truetype(FONT_REG, FONT_SIZE)
    bold = ImageFont.truetype(FONT_BOLD, FONT_SIZE)
    imgs = [render(f, font, bold) for f in frames]

    W = max(i.width for i in imgs)
    H = max(i.height for i in imgs)
    canvas = []
    for i in imgs:
        if (i.width, i.height) != (W, H):
            c = Image.new("RGB", (W, H), BG)
            c.paste(i, (0, 0))
            i = c
        canvas.append(i.convert("P", palette=Image.ADAPTIVE, colors=64))

    canvas[0].save("screenshot.gif", save_all=True, append_images=canvas[1:],
                   duration=1000, loop=0, optimize=False)
    print(f"saved screenshot.gif  {W}x{H}  {len(canvas)} frames")


if __name__ == "__main__":
    main()
