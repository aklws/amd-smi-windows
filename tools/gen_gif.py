"""Render an amd-smi demo GIF for the README.

Sequence: a prompt where "amd-smi" is typed character by character, then the
terminal output appears and a few live samples show the numbers changing.

Usage: python tools/gen_gif.py [path-to-amd-smi.exe]
"""
import subprocess, sys
from PIL import Image, ImageDraw, ImageFont

FONT_REG = r"C:\Windows\Fonts\consola.ttf"
FONT_BOLD = r"C:\Windows\Fonts\consolab.ttf"
FONT_SIZE = 15
LINE_H = 19
PAD_X, PAD_Y = 14, 12

BG = (18, 18, 22)
FG = (218, 220, 226)       # default text (title row included - no accent)
DIM = (104, 108, 118)      # border strokes
PROMPT = (120, 220, 140)   # shell prompt
CURSOR = (218, 220, 226)

BIN = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files\AMD\ROCm\7.2\bin\amd-smi.exe"

PROMPT_TEXT = "PS C:\\> "


def collect_frames(n=6, width=90):
    """Run amd-smi -i 700 -n N and split the output into per-refresh frames."""
    out = subprocess.run(
        [BIN, "-width", str(width), "-i", "700", "-n", str(n)],
        capture_output=True, text=True, encoding="utf-8", errors="replace",
    )
    lines = out.stdout.replace("\r", "").split("\n")
    starts = [i for i, l in enumerate(lines)
              if l.startswith("+") and i + 1 < len(lines) and "AMD-SMI" in lines[i + 1]]
    frames = []
    for k, s in enumerate(starts):
        e = starts[k + 1] if k + 1 < len(starts) else len(lines)
        frames.append(lines[s:e])
    return [[l.rstrip() for l in f] for f in frames if f]


def char_w(font):
    return font.getlength("M")


def render_terminal(lines, font, bold, width_cols, show_cursor_at=None,
                    cursor_on=True):
    """Draw `lines` (list of strings) as a terminal screen.

    show_cursor_at: (row, col) to draw the block cursor after the text
    """
    cw = char_w(font)
    w = int(width_cols * cw) + PAD_X * 2
    h = len(lines) * LINE_H + PAD_Y * 2
    img = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(img)
    for row, line in enumerate(lines):
        x = PAD_X
        y = PAD_Y + row * LINE_H
        is_prompt = line.startswith(PROMPT_TEXT)
        for i, ch in enumerate(line):
            if is_prompt and i < len(PROMPT_TEXT):
                col = PROMPT
            elif ch in "|+=" or (ch == "-" and is_rule(line)):
                col = DIM
            else:
                col = FG
            d.text((x, y), ch, font=font, fill=col)
            x += cw
    # block cursor
    if show_cursor_at and cursor_on:
        r, c = show_cursor_at
        cx = PAD_X + c * cw
        cy = PAD_Y + r * LINE_H
        d.rectangle([cx, cy + 1, cx + cw - 1, cy + LINE_H - 2], fill=CURSOR)
    return img


def is_rule(line):
    s = line.strip()
    return len(s) > 10 and set(s) <= set("+-=")


def main():
    sample_frames = collect_frames(6, 90)
    print(f"collected {len(sample_frames)} frames")
    font = ImageFont.truetype(FONT_REG, FONT_SIZE)
    bold = ImageFont.truetype(FONT_BOLD, FONT_SIZE)

    # the terminal screen is as wide as the widest table line
    width_cols = max(len(l) for f in sample_frames for l in f)
    print("terminal cols:", width_cols)

    imgs = []
    durations = []

    # 1. type "amd-smi" character by character on the prompt line
    cmd = "amd-smi"
    for n in range(0, len(cmd) + 1):
        typed = PROMPT_TEXT + cmd[:n]
        img = render_terminal([typed], font, bold, width_cols,
                              show_cursor_at=(0, len(typed)), cursor_on=True)
        imgs.append(img)
        durations.append(140)

    # 2. press Enter: prompt line contains the full command (no cursor)
    imgs.append(render_terminal([PROMPT_TEXT + cmd], font, bold, width_cols))
    durations.append(250)

    # 3. output appears: each live sample becomes one frame
    for f in sample_frames:
        imgs.append(render_terminal([PROMPT_TEXT + cmd] + f, font, bold, width_cols))
        durations.append(1000)

    # unify size
    W = max(i.width for i in imgs)
    H = max(i.height for i in imgs)
    out = []
    for i in imgs:
        if (i.width, i.height) != (W, H):
            c = Image.new("RGB", (W, H), BG)
            c.paste(i, (0, 0))
            i = c
        out.append(i.convert("P", palette=Image.ADAPTIVE, colors=64))

    out[0].save("screenshot.gif", save_all=True, append_images=out[1:],
                duration=durations, loop=0, optimize=False)
    print(f"saved screenshot.gif  {W}x{H}  {len(out)} frames")


if __name__ == "__main__":
    main()
