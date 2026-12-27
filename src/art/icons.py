#!/usr/bin/env python3
"""Draws the button icons and writes icons.bin (64 x 64 each, premultiplied BGRA, one after the
other, packed with deflate). icons.h makes the size from it that the screen needs, 16 x 16 at 100%.

Needs: rsvg-convert, python3-pil, python3-numpy. The order here is the order of enum Icon in icons.h.
All drawings are our own, in the style of Windows XP: soft gradients, a darker outline, a shine on top.
"""
import io, os, subprocess, sys, zlib
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 16

GRADIENTS = {
    "green": ("#b9f0a0", "#4fc02c", "#23860f"), "blue": ("#c3dcff", "#4a8df0", "#1b4fc0"),
    "red": ("#ffb9a0", "#ee4a2a", "#b01a08"), "gold": ("#fff6c0", "#ffd24a", "#e89a10"),
    "skin": ("#fff0c8", "#ffd48a", "#eda848"), "paper": ("#ffffff", "#f4f7fd", "#cddaf0"),
    "steel": ("#ffffff", "#c8d2e2", "#8492ac"), "glass": ("#f2faff", "#a8d4fa", "#62a4e6"),
    "roof": ("#ff9a7a", "#e2502c", "#a82a10"), "dark": ("#7c8494", "#4a5264", "#2a3040"),
}

def defs():
    s = ""
    for n, (a, b, c) in GRADIENTS.items():
        s += (f'<linearGradient id="{n}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{a}"/>'
              f'<stop offset=".5" stop-color="{b}"/><stop offset="1" stop-color="{c}"/></linearGradient>')
    return "<defs>" + s + "</defs>"

def ball(color, edge, inside):
    """The round, shiny button of the XP toolbars and the media player."""
    return (f'<circle cx="8" cy="8" r="7.3" fill="url(#{color})" stroke="{edge}" stroke-width=".9"/>'
            f'<ellipse cx="8" cy="4.4" rx="5" ry="2.6" fill="#fff" opacity=".42"/>'
            f'<g fill="#fff" stroke="none">{inside}</g>')

def cross(size, x=8, y=8, w=2.6):
    return (f'<path d="M{x-size} {y-size}L{x+size} {y+size}M{x+size} {y-size}L{x-size} {y+size}" fill="none" '
            f'stroke="{{}}" stroke-width="{w}" stroke-linecap="round"/>')

SCREEN = ('<rect x=".9" y="1.9" width="14.2" height="10.2" rx="1.2" fill="url(#steel)" stroke="#4c5a78" stroke-width=".9"/>'
          '<rect x="2.7" y="3.7" width="10.6" height="6.6" fill="url(#blue)" stroke="#1c3f94" stroke-width=".6"/>'
          '<path d="M6 12.4h4l.8 2.1H5.2z" fill="url(#steel)" stroke="#4c5a78" stroke-width=".7"/>')
THUMB = ('<path d="M5.2 7.4C6.8 6.6 7.8 4.6 7.9 2.3C8 .9 10.3 .8 10.6 2.7C10.8 4 10.5 5.2 10.1 6.3H13.4C15.2 6.3 15.4 8.1 14.4 8.7'
         'C15.3 9.3 15.1 10.7 14.1 11C14.7 11.7 14.3 12.8 13.4 13C13.7 14 13 14.7 12 14.7H8.4C7.1 14.7 6.4 14 5.2 13.8Z" '
         'fill="url(#skin)" stroke="#9a5a14" stroke-width=".9" stroke-linejoin="round"/>'
         '<path d="M11.6 8.8h2.5M11.4 11h2.4M11.2 13h2" stroke="#c98a3a" stroke-width=".6" fill="none"/>'
         '<rect x="1" y="7" width="4" height="7.6" rx=".8" fill="url(#blue)" stroke="#173f9c" stroke-width=".9"/>')
PERSON = ('<path d="M1.6 14.4C1.6 10.6 4 9.4 6.6 9.4S11.6 10.6 11.6 14.4Z" fill="url(#blue)" stroke="#173f9c" stroke-width=".9" stroke-linejoin="round"/>'
          '<circle cx="6.6" cy="5.2" r="3.6" fill="url(#skin)" stroke="#9a5a14" stroke-width=".9"/>'
          '<path d="M3 4.9C3 .6 10.2 .6 10.2 4.9C8.6 4.4 7.6 3.9 6.9 3.2C6 4.2 4.6 4.8 3 4.9Z" fill="#8a4a18"/>')
BELL = ('<path d="M8 1.2C8.9 1.2 9.3 1.8 9.3 2.5C11.6 3.2 12.4 5 12.5 7.4C12.6 9.6 13.2 10.6 14.4 11.8H1.6C2.8 10.6 3.4 9.6 3.5 7.4C3.6 5 4.4 3.2 6.7 2.5C6.7 1.8 7.1 1.2 8 1.2Z" '
        'fill="url(#gold)" stroke="#9a6206" stroke-width=".9" stroke-linejoin="round"/>'
        '<path d="M6.2 12.4a1.9 1.9 0 0 0 3.6 0z" fill="#b87a10" stroke="#8a5806" stroke-width=".6"/>'
        '<path d="M5.6 5.2C5.9 4.3 6.4 3.9 7.2 3.7" stroke="#fff" stroke-width="1.1" fill="none" stroke-linecap="round" opacity=".9"/>')
ARROWS = '<g fill="none" stroke="#fff" stroke-width="1.1">{}</g>'
BUBBLE = ('<path d="M2.2 1.6H13.8C14.7 1.6 15.2 2.2 15.2 3V9.6C15.2 10.4 14.7 11 13.8 11H7.6L4 14.6V11H2.2C1.3 11 .8 10.4 .8 9.6V3C.8 2.2 1.3 1.6 2.2 1.6Z" '
          'fill="url(#{})" stroke="{}" stroke-width=".9" stroke-linejoin="round"/>')
FILM = ('<rect x="{x}" y="{y}" width="11" height="8.6" rx=".8" fill="url(#dark)" stroke="#1c2230" stroke-width=".8"/>'
        '<rect x="{a}" y="{y1}" width="6.2" height="6.6" fill="url(#glass)"/>'
        '<path d="M{b} {y1}v6.6M{c} {y1}v6.6" stroke="#fff" stroke-width="1.1" stroke-dasharray="1.2 1.5" fill="none"/>')

def film(x, y): return FILM.format(x=x, y=y, a=x + 2.4, y1=y + 1, b=x + 1.2, c=x + 9.8)

ICONS = [
    ("HOME", '<path d="M3 7.4V14.4H13V7.4L8 2.8Z" fill="url(#paper)" stroke="#6a7488" stroke-width=".9"/>'
             '<rect x="6.6" y="9.4" width="3" height="5" fill="url(#blue)" stroke="#173f9c" stroke-width=".6"/>'
             '<rect x="11" y="2" width="1.8" height="3.4" fill="#b8644a" stroke="#6e2a14" stroke-width=".5"/>'
             '<path d="M.7 8.3L8 1.2L15.3 8.3L13.9 9.5L8 3.9L2.1 9.5Z" fill="url(#roof)" stroke="#8a200a" stroke-width=".7" stroke-linejoin="round"/>'),
    ("SEARCH", '<path d="M9.8 9.8L14 14" stroke="#7a3c08" stroke-width="3.3" stroke-linecap="round"/>'
               '<path d="M10.2 10.2L13.9 13.9" stroke="#f0a848" stroke-width="1.7" stroke-linecap="round"/>'
               '<circle cx="6.3" cy="6.3" r="4.9" fill="url(#glass)" stroke="#55648a" stroke-width="1.4"/>'
               '<path d="M3.6 6C3.8 4.4 4.9 3.5 6.4 3.4" stroke="#fff" stroke-width="1.3" fill="none" stroke-linecap="round"/>'),
    ("SIGN_IN", '<path d="M7.6 7.2L14.6 14.2V15.2H12.2V13.7H10.8V12.2H9.4V10.6L6.6 8.6Z" fill="url(#gold)" stroke="#8a5a06" stroke-width=".8" stroke-linejoin="round"/>'
                '<circle cx="5.3" cy="5.3" r="4.4" fill="url(#gold)" stroke="#8a5a06" stroke-width=".9"/>'
                '<circle cx="4.2" cy="4.2" r="1.3" fill="#fff" stroke="#8a5a06" stroke-width=".8"/>'),
    ("SIGN_OUT", '<path d="M1 1.4H8.6V14.6H1Z" fill="url(#steel)" stroke="#4c5a78" stroke-width=".9"/>'
                 '<path d="M1.4 1.4L6 3.2V15.4L1.4 14.4Z" fill="url(#gold)" stroke="#8a5a06" stroke-width=".7" stroke-linejoin="round"/>'
                 '<circle cx="4.8" cy="9.2" r=".7" fill="#6a4404"/>'
                 '<path d="M7.4 6.6H10.8V4.2L15.4 8.2L10.8 12.2V9.8H7.4Z" fill="url(#red)" stroke="#8a1206" stroke-width=".8" stroke-linejoin="round"/>'),
    ("CANCEL", cross(4.6, w=4.2).format("#8e1204") + cross(4.6, w=2.6).format("#ee4a2a")
               + '<path d="M3.4 3.2L7.6 7.4M12.4 3.4L10.6 5.2" stroke="#ffb9a0" stroke-width=".9" stroke-linecap="round"/>'),
    ("BACK", ball("green", "#1c6a0c", '<path d="M7.6 3.7V6.4H12.2V9.6H7.6V12.3L3.2 8Z"/>')),
    ("PAUSE", ball("blue", "#143c96", '<rect x="4.9" y="4.4" width="2.3" height="7.2" rx=".5"/><rect x="8.8" y="4.4" width="2.3" height="7.2" rx=".5"/>')),
    ("PLAY", ball("blue", "#143c96", '<path d="M6 4L12 8L6 12Z"/>')),
    ("REPLAY", ball("blue", "#143c96", '<path d="M11.5 8.2A3.6 3.6 0 1 1 9 4.8" fill="none" stroke="#fff" stroke-width="1.7"/><path d="M8.2 2.4L12.3 4.9L8.3 7.3Z"/>')),
    ("FULL", SCREEN + ARROWS.format('<path d="M4 6.2V4.7H5.8M10.2 4.7H12V6.2M12 7.9V9.4H10.2M5.8 9.4H4V7.9"/>')),
    ("EXIT_FULL", SCREEN + '<rect x="4.6" y="5" width="5" height="3.8" fill="url(#paper)" stroke="#fff" stroke-width=".7"/><rect x="4.6" y="5" width="5" height="1.2" fill="#173f9c"/>'),
    ("LIKE", THUMB),
    ("DISLIKE", '<g transform="matrix(1 0 0 -1 0 16)">' + THUMB.replace("url(#skin)", "url(#skin2)").replace("url(#blue)", "url(#red)").replace("#173f9c", "#8a1206") + "</g>"),
    ("SIMILAR", film(4.4, 1.4) + film(.6, 6)),
    ("COMMENTS", BUBBLE.format("gold", "#9a6a08") + '<path d="M3.4 4.6H12.6M3.4 6.5H12.6M3.4 8.4H9.4" stroke="#8a5a06" stroke-width=".9"/>'),
    ("NEWEST", '<circle cx="8" cy="8" r="7" fill="url(#steel)" stroke="#3c5080" stroke-width="1"/><circle cx="8" cy="8" r="5.3" fill="#fff" stroke="#8aa0cc" stroke-width=".5"/>'
               '<path d="M8 4V8.2L10.8 9.8" stroke="#1b3f9c" stroke-width="1.4" fill="none" stroke-linecap="round" stroke-linejoin="round"/><circle cx="8" cy="8.1" r=".9" fill="#d03018"/>'),
    ("SEND", '<rect x=".9" y="3.2" width="14.2" height="10" rx=".8" fill="url(#paper)" stroke="#55648a" stroke-width=".9"/>'
             '<path d="M1.3 12.8L6.4 8M14.7 12.8L9.6 8" stroke="#8a9ab8" stroke-width=".7" fill="none"/>'
             '<path d="M1.3 3.6L8 9.4L14.7 3.6" fill="#fff" stroke="#55648a" stroke-width=".9" stroke-linejoin="round"/>'
             '<circle cx="12.6" cy="4.4" r="2.4" fill="url(#red)" stroke="#8a1206" stroke-width=".6"/>'),
    ("REPLY", BUBBLE.format("paper", "#55648a") + '<path d="M7.2 3L3.2 6.2L7.2 9.4V7.5C9.4 7.4 11 7.9 12.4 9.6C12.2 6.7 10.4 5 7.2 4.9Z" fill="url(#green)" stroke="#1c6a0c" stroke-width=".6" stroke-linejoin="round"/>'),
    ("SUBSCRIBE", BELL + '<circle cx="12.2" cy="12.2" r="3.4" fill="url(#green)" stroke="#1c6a0c" stroke-width=".7"/><path d="M12.2 10.3V14.1M10.3 12.2H14.1" stroke="#fff" stroke-width="1.3"/>'),
    ("SUBSCRIBED", BELL + '<path d="M8.6 11.6L10.9 13.9L15 8.8" fill="none" stroke="#176008" stroke-width="3"/><path d="M8.6 11.6L10.9 13.9L15 8.8" fill="none" stroke="#66d83e" stroke-width="1.6"/>'),
    ("CHANNEL", PERSON + '<path d="M10.4 8.6L15.3 11.5L10.4 14.4Z" fill="url(#red)" stroke="#8a1206" stroke-width=".7" stroke-linejoin="round"/>'),
    ("VIDEOS", '<g transform="translate(-1.1 -1.4) scale(1.13)">' + film(2.6, 4) + '</g><path d="M6.7 5.9L11 8.4L6.7 10.9Z" fill="#fff" stroke="#173f9c" stroke-width=".6"/>'),
    ("OPTIONS", '<path d="M8 .9L9.3 1L9.8 3L11 3.5L12.8 2.5L14 3.9L12.9 5.6L13.3 6.7L15.2 7.3V9L13.3 9.5L12.8 10.7L13.8 12.4L12.5 13.7L10.8 12.7L9.7 13.2L9.1 15.1H7.2L6.7 13.2L5.5 12.7L3.7 13.7L2.4 12.4L3.4 10.7L2.9 9.5L.9 9V7.3L2.9 6.8L3.4 5.5L2.4 3.8L3.7 2.5L5.5 3.5L6.6 3L7.1 1Z" fill="url(#steel)" stroke="#44547a" stroke-width=".9" stroke-linejoin="round"/>'
                '<circle cx="8.1" cy="8.1" r="2.7" fill="url(#blue)" stroke="#173f9c" stroke-width=".9"/>'),
    ("INFO", ball("blue", "#143c96", '<circle cx="8" cy="4.3" r="1.25"/><path d="M6.2 6.6H9.1V11.2H10.2V12.5H6V11.2H7.1V7.9H6.2Z"/>')),
    ("OK", '<path d="M2.4 8.6L6.2 12.6L13.6 3.4" fill="none" stroke="#176008" stroke-width="4.2" stroke-linecap="round" stroke-linejoin="round"/>'
           '<path d="M2.4 8.6L6.2 12.6L13.6 3.4" fill="none" stroke="#58cc30" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"/>'
           '<path d="M2.6 8.2L6 11.6L13.2 3" fill="none" stroke="#c8f8a8" stroke-width=".8" stroke-linecap="round"/>'),
    ("SKIP", ball("green", "#1c6a0c", '<path d="M3.6 4.4L7.4 8L3.6 11.6ZM7.2 4.4L11 8L7.2 11.6Z"/><rect x="11" y="4.4" width="1.7" height="7.2"/>')),
    ("SHORTS", '<rect x="3.6" y=".8" width="8.8" height="14.4" rx="1.4" fill="url(#dark)" stroke="#1c2230" stroke-width=".9"/>'
               '<rect x="4.9" y="2.4" width="6.2" height="10.2" fill="url(#glass)"/><path d="M6.6 5.1L10.4 7.5L6.6 9.9Z" fill="#fff" stroke="#173f9c" stroke-width=".6"/><circle cx="8" cy="13.9" r=".6" fill="#fff"/>'),
    ("PLAYLISTS", '<rect x="1.4" y="1" width="13.2" height="14" rx=".8" fill="url(#paper)" stroke="#55648a" stroke-width=".9"/>'
                  '<path d="M7 4.2H12.8M7 8H12.8M7 11.8H12.8" stroke="#55648a" stroke-width="1.1"/>'
                  '<path d="M3 2.6L5.7 4.2L3 5.8ZM3 6.4L5.7 8L3 9.6ZM3 10.2L5.7 11.8L3 13.4Z" fill="#2f9a14"/>'),
    ("LINK", '<g fill="none" stroke-linecap="round"><g transform="rotate(-45 8 8)"><rect x=".6" y="5.6" width="8" height="4.8" rx="2.4" stroke="#143c96" stroke-width="2.4"/><rect x="7.4" y="5.6" width="8" height="4.8" rx="2.4" stroke="#143c96" stroke-width="2.4"/>'
             '<rect x=".6" y="5.6" width="8" height="4.8" rx="2.4" stroke="#8db8ff" stroke-width="1.1"/><rect x="7.4" y="5.6" width="8" height="4.8" rx="2.4" stroke="#8db8ff" stroke-width="1.1"/></g></g>'),
    ("LIVE", '<circle cx="8" cy="8" r="2.6" fill="url(#red)" stroke="#8a1206" stroke-width=".9"/>'
             '<g fill="none" stroke="#c4200c" stroke-width="1.5" stroke-linecap="round"><path d="M4.6 4.6A4.8 4.8 0 0 0 4.6 11.4M11.4 4.6A4.8 4.8 0 0 1 11.4 11.4"/>'
             '<path d="M2.4 2.5A7.8 7.8 0 0 0 2.4 13.5M13.6 2.5A7.8 7.8 0 0 1 13.6 13.5"/></g>'),
    ("PODCASTS", '<path d="M3.4 7V8.2A4.6 4.6 0 0 0 12.6 8.2V7M8 12.8V14.6M4.8 14.8H11.2" fill="none" stroke="#44547a" stroke-width="1.4" stroke-linecap="round"/>'
                 '<rect x="5.2" y=".8" width="5.6" height="10.2" rx="2.8" fill="url(#steel)" stroke="#44547a" stroke-width=".9"/>'
                 '<path d="M5.7 3.6H10.3M5.7 5.4H10.3" stroke="#6a7a9c" stroke-width=".7"/><path d="M5.6 7H10.4V8.2A2.4 2.4 0 0 1 5.6 8.2Z" fill="url(#blue)"/>'),
    ("DOWNLOAD", '<path d="M1.6 9.6H4.4V12H11.6V9.6H14.4V14.6H1.6Z" fill="url(#steel)" stroke="#4c5a78" stroke-width=".9" stroke-linejoin="round"/>'
                 '<path d="M6 1H10V5.6H12.8L8 10.6L3.2 5.6H6Z" fill="url(#green)" stroke="#1c6a0c" stroke-width=".9" stroke-linejoin="round"/>'),
    ("HISTORY", '<circle cx="8.6" cy="8" r="5" fill="#fff"/><path d="M3.1 10.2A6 6 0 1 0 3.4 5" fill="none" stroke="#176008" stroke-width="2.6"/>'
                '<path d="M3.1 10.2A6 6 0 1 0 3.4 5" fill="none" stroke="#58cc30" stroke-width="1.3"/>'
                '<path d="M.7 2.2L6.4 3.4L2.2 7.6Z" fill="url(#green)" stroke="#176008" stroke-width=".7" stroke-linejoin="round"/>'
                '<path d="M8.6 4.8V8.2L11 9.6" fill="none" stroke="#1b3f9c" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round"/>'),
    ("SUBTITLES", '<rect x=".9" y="1.9" width="14.2" height="12.2" rx="1.2" fill="url(#steel)" stroke="#4c5a78" stroke-width=".9"/>'
                  '<rect x="2.6" y="3.6" width="10.8" height="8.8" fill="url(#blue)" stroke="#1c3f94" stroke-width=".6"/>'
                  '<path d="M3.4 7.6H12.6V11.6H3.4Z" fill="#101828"/><path d="M4.4 8.8H11.6M5.6 10.6H10.4" stroke="#fff" stroke-width="1.1"/>'),
]

def draw(body, size):
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16">' + defs().replace("</defs>",
           '<linearGradient id="skin2" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#fff0c8"/><stop offset=".5" stop-color="#ffd48a"/>'
           '<stop offset="1" stop-color="#eda848"/></linearGradient></defs>') + body + "</svg>")
    png = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size)], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    return Image.open(io.BytesIO(png)).convert("RGBA")

def premultiplied(im):
    a = np.asarray(im).astype(float)
    a[..., :3] *= a[..., 3:] / 255
    return a

if __name__ == "__main__":
    out, show = b"", Image.new("RGB", (len(ICONS) * 20 + 4, 24), "#ece9d8")
    big = Image.new("RGB", (6 * 110, 5 * 110 + 30), "#ece9d8")
    for i, (name, body) in enumerate(ICONS):
        large = premultiplied(draw(body, SIZE * 4))
        out += large.round().astype("uint8")[..., [2, 1, 0, 3]].tobytes()
        a = large.reshape(SIZE, 4, SIZE, 4, 4).mean(axis=(1, 3)).round().astype("uint8")
        if len(sys.argv) > 1:
            s = a.astype(float)
            s = (s[..., :3] + np.array([236, 233, 216]) * (1 - s[..., 3:] / 255)).round().astype("uint8")
            show.paste(Image.fromarray(s), (4 + i * 20, 4))
            big.paste(Image.fromarray(s).resize((96, 96), 0), (7 + i % 6 * 110, 7 + i // 6 * 110))
    with open(os.path.join(HERE, "..", "icons.bin"), "wb") as f:
        c = zlib.compressobj(9, zlib.DEFLATED, -15)
        f.write(c.compress(out) + c.flush())
    if len(sys.argv) > 1:          # a picture of all of them, to look at
        big.paste(show, (0, 5 * 110))
        big.save(sys.argv[1])
    print(len(ICONS), "icons")
