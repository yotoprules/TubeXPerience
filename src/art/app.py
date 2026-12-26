#!/usr/bin/env python3
"""Draws the icon of the program and writes app.ico: an old television with a green play button.

Needs: rsvg-convert, python3-pil, python3-numpy. Our own drawing, in the style of Windows XP.
XP shows 48 (Explorer), 32 (desktop, Alt+Tab) and 16 (title bar, taskbar). It does not know
PNG inside icons, so all are plain bitmaps: 32 bit with soft edges, and 256 colors for simple screens.
"""
import io, os, struct, subprocess, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))

DEFS = """<defs>
<linearGradient id="body" x1="0" y1="0" x2=".35" y2="1"><stop offset="0" stop-color="#fdfeff"/><stop offset=".35" stop-color="#c9d8f0"/><stop offset="1" stop-color="#6d8cc4"/></linearGradient>
<linearGradient id="side" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#8fa9d8"/><stop offset="1" stop-color="#3b5798"/></linearGradient>
<linearGradient id="top" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffffff"/><stop offset="1" stop-color="#d5e0f4"/></linearGradient>
<linearGradient id="tube" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0b3aa8"/><stop offset=".55" stop-color="#2f7be8"/><stop offset="1" stop-color="#9fd4ff"/></linearGradient>
<linearGradient id="play" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#d6ffb0"/><stop offset=".45" stop-color="#6fdc30"/><stop offset="1" stop-color="#1f8f0c"/></linearGradient>
<linearGradient id="shine" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".75"/><stop offset="1" stop-color="#fff" stop-opacity=".08"/></linearGradient>
<radialGradient id="shade"><stop offset="0" stop-color="#000" stop-opacity=".42"/><stop offset="1" stop-color="#000" stop-opacity="0"/></radialGradient>
<radialGradient id="knob" cx=".35" cy=".3" r=".8"><stop offset="0" stop-color="#fff3b8"/><stop offset=".5" stop-color="#ffc62e"/><stop offset="1" stop-color="#c47a04"/></radialGradient>
</defs>"""

# 48 x 48, turned a little to the side as XP's own icons are
LARGE = """
<ellipse cx="25" cy="43.6" rx="21" ry="3.6" fill="url(#shade)"/>
<path d="M21.5 13L11.5 3.5M23 13L33 2.8" stroke="#44506c" stroke-width="2.6" stroke-linecap="round"/>
<path d="M21.5 13L11.5 3.5M23 13L33 2.8" stroke="#dfe6f4" stroke-width="1.1" stroke-linecap="round"/>
<circle cx="11.3" cy="3.4" r="2.1" fill="url(#knob)" stroke="#8a5806" stroke-width=".7"/><circle cx="33.2" cy="2.9" r="2.1" fill="url(#knob)" stroke="#8a5806" stroke-width=".7"/>
<path d="M9 40.5h6l-1 3.6h-4zM30 40.5h6l-1 3.6h-4z" fill="#3a4a72" stroke="#26345a" stroke-width=".7"/>
<path d="M39.5 14.6L45.2 11.8Q46 11.6 46 12.6V35.6Q46 36.6 45.2 37.2L39.5 41Z" fill="url(#side)" stroke="#2a4180" stroke-width="1" stroke-linejoin="round"/>
<path d="M42.2 18v14.6M44 17v14" stroke="#24386e" stroke-width=".8" opacity=".7"/>
<path d="M4.6 14.2L10.8 10.6H44.6Q46 10.8 45.4 11.8L39.8 14.8Z" fill="url(#top)" stroke="#5a75ae" stroke-width=".9" stroke-linejoin="round"/>
<rect x="2.6" y="13.6" width="37.6" height="27.6" rx="4" fill="url(#body)" stroke="#2f4a8c" stroke-width="1.2"/>
<path d="M4.2 19Q4.2 15.1 7.4 15.1H36" stroke="#fff" stroke-width="1.1" fill="none" opacity=".95"/>
<rect x="6" y="17" width="25" height="20.8" rx="4.6" fill="#1b2c5c"/>
<rect x="7.2" y="18.2" width="22.6" height="18.4" rx="3.8" fill="url(#tube)" stroke="#0a2468" stroke-width=".6"/>
<path d="M14.2 20.6Q14.2 19.4 15.3 20L26.4 26.5Q27.5 27.3 26.4 28.1L15.3 34.6Q14.2 35.2 14.2 34Z" fill="url(#play)" stroke="#0f4f04" stroke-width="1" stroke-linejoin="round"/>
<path d="M15.4 21.6L24 26.7Q19 27.3 15.4 26.6Z" fill="#fff" opacity=".55"/>
<path d="M8 22Q8 19 11 19H26Q29 19 29 22V23.4Q18 22.6 8 27Z" fill="url(#shine)" opacity=".62"/>
<circle cx="35.6" cy="20.6" r="2.5" fill="url(#knob)" stroke="#8a5806" stroke-width=".8"/><circle cx="35.6" cy="27.2" r="2.5" fill="url(#knob)" stroke="#8a5806" stroke-width=".8"/>
<path d="M33.4 32h4.6M33.4 34.2h4.6M33.4 36.4h4.6" stroke="#3a5290" stroke-width="1.1"/>
"""

# 16 x 16: only what can still be seen at that size
SMALL = """
<path d="M7 4L4 1M8.4 4L11.6 1" stroke="#4a5878" stroke-width="1.2" stroke-linecap="round"/>
<circle cx="3.9" cy="1.1" r=".9" fill="#ffc62e"/><circle cx="11.8" cy="1.1" r=".9" fill="#ffc62e"/>
<path d="M3 14.2h2.4v1.3H3zM10.6 14.2H13v1.3h-2.4z" fill="#33446e"/>
<rect x=".5" y="3.7" width="15" height="10.8" rx="1.9" fill="url(#body)" stroke="#2f4a8c" stroke-width="1"/>
<rect x="2" y="5" width="9.6" height="8.2" rx="1.2" fill="url(#tube)" stroke="#142a66" stroke-width=".8"/>
<path d="M5 6.1L10 9.1L5 12.1Z" fill="url(#play)" stroke="#e9ffdc" stroke-width=".5" stroke-linejoin="round"/>
<circle cx="13.5" cy="6.6" r="1" fill="#ffb80e" stroke="#a86804" stroke-width=".4"/><circle cx="13.5" cy="9.2" r="1" fill="#ffb80e" stroke="#a86804" stroke-width=".4"/>
<path d="M12.7 11.6h1.7" stroke="#3a5290" stroke-width=".9"/>
"""

def draw(size):
    body, box = (SMALL, 16) if size <= 24 else (LARGE, 48)
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {box} {box}">{DEFS}{body}</svg>'
    png = subprocess.run(["rsvg-convert", "-w", str(size * 4), "-h", str(size * 4)], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    a = np.asarray(Image.open(io.BytesIO(png)).convert("RGBA")).astype(float)
    a[..., :3] *= a[..., 3:] / 255                     # averaged with the transparency taken into account
    a = a.reshape(size, 4, size, 4, 4).mean(axis=(1, 3))
    a[..., :3] = np.where(a[..., 3:] > 0, a[..., :3] * 255 / np.maximum(a[..., 3:], .01), 0)
    return a.round().clip(0, 255).astype("uint8")

def bits(mask):
    """One bit per pixel, bottom row first, each row filled up to 32 bits."""
    rows = np.packbits(mask[::-1], axis=1)
    return np.pad(rows, ((0, 0), (0, -rows.shape[1] % 4))).tobytes()

def image(a, depth):
    n = len(a)
    clear = a[..., 3] < 128 if depth == 8 else a[..., 3] == 0
    if depth == 32: colors, pixels = b"", a[::-1][..., [2, 1, 0, 3]].tobytes()
    else:
        rgb = a[..., :3].copy()
        rgb[clear] = 0                                 # XP combines the picture with what is behind it
        p = Image.fromarray(rgb).quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        table = (p.getpalette() + [0] * 768)[:765]
        index = np.asarray(p).copy()
        index[clear] = 255
        colors = b"".join(bytes((table[i + 2], table[i + 1], table[i], 0)) for i in range(0, 765, 3)) + bytes(4)
        pixels = np.pad(index[::-1], ((0, 0), (0, -n % 4))).tobytes()
    head = struct.pack("<IiiHHIIiiII", 40, n, n * 2, 1, depth, 0, 0, 0, 0, 0, 0)
    return head + colors + pixels + bits(clear)

if __name__ == "__main__":
    sizes = [64, 48, 40, 32, 24, 20, 16]           # 64, 40 and 20 are for 200%, 250% and 125% on newer Windows
    made = {n: draw(n) for n in sizes}
    parts = [(n, d, image(made[n], d)) for d in (8, 32) for n in sizes if d == 32 or n in (48, 32, 24, 16)]
    out, at = struct.pack("<HHH", 0, 1, len(parts)), 6 + 16 * len(parts)
    for n, d, b in parts:
        out += struct.pack("<BBBBHHII", n, n, 0, 0, 1, d, len(b), at)
        at += len(b)
    with open(os.path.join(HERE, "..", "app.ico"), "wb") as f:
        f.write(out + b"".join(b for _, _, b in parts))
    if len(sys.argv) > 1:          # a picture of all of them, to look at
        show = Image.new("RGB", (760, 330), "#ece9d8")
        x = 10
        for n, zoom in ((48, 6), (32, 6), (24, 6), (16, 6)):
            im = Image.fromarray(made[n], "RGBA")
            show.paste(im, (x, 8), im)
            b = im.resize((n * zoom // (2 if n > 24 else 1), n * zoom // (2 if n > 24 else 1)), 0)
            show.paste(b, (x, 66), b)
            x += b.width + 14
        b = Image.fromarray(made[48], "RGBA").resize((240, 240), 0)
        show.paste(b, (515, 66), b)
        show.save(sys.argv[1])
    print(len(out), "+", len(parts), "pictures")
