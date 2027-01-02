#!/usr/bin/env python3
"""Draws the button icons and writes icons.bin (64 x 64 each, premultiplied BGRA, one after the
other, packed with deflate). icons.h makes the size from it that the screen needs, 16 x 16 at 100%.

Needs: rsvg-convert, python3-pil, python3-numpy. The order here is the order of enum Icon in icons.h.
All drawings are our own, in the style of Windows XP: light from the upper left, soft gradients, a shadow at the
lower right. They are drawn on 48 x 48 units, as large as its largest icons.
"""
import io, math, os, subprocess, sys, zlib
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 16

# Each goes from the upper left to the lower right, where the light does not reach.
GRADIENTS = {
    "green": ("#a6ec7c", "#41b81e", "#0c6a04"), "blue": ("#cfe6ff", "#4b8cf0", "#1238a8"),
    "red": ("#ff9a78", "#ee4018", "#a81400"), "gold": ("#fff8b0", "#ffcf28", "#c88400"),
    "orange": ("#f6c070", "#e0952c", "#b86a08"), "skin": ("#ffdc9c", "#f5a548", "#c8661a"),
    "face": ("#ffcf8a", "#f0922e", "#b0500c"), "paper": ("#ffffff", "#f4f8ff", "#bcd0f0"),
    "metal": ("#ffffff", "#c4c8dc", "#686c90"), "violet": ("#d4d4fa", "#9494dc", "#50509c"),
    "screen": ("#c4f4ff", "#58b8fa", "#1c6cdc"), "glass": ("#ffffff", "#c0ecff", "#68b4ee"),
    "sea": ("#7cc8ff", "#1c74e0", "#042c88"), "roof": ("#f88850", "#d04a1c", "#8a2404"),
    "wall": ("#ffffff", "#e8f2ff", "#a8c4ea"), "side": ("#c8dcf8", "#90b4e8", "#5c84c4"),
    "hair": ("#a86a34", "#6c3a10", "#341800"), "fair": ("#ffe8a0", "#d8a448", "#946010"),
    "shirt": ("#9cb8ff", "#3c62dc", "#1a2c98"), "sweater": ("#a8dc88", "#3c9c34", "#145c14"),
    "dark": ("#70788c", "#343a4c", "#10141f"), "bubble": ("#ffeca0", "#fcc040", "#d08a10"),
    "cloud": ("#ffffff", "#e0f0ff", "#88b4e4"), "cross": ("#f43850", "#e0102c", "#980418"),
}

def defs():
    s = ""
    for n, (a, b, c) in GRADIENTS.items():
        s += (f'<linearGradient id="{n}" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{a}"/>'
              f'<stop offset=".5" stop-color="{b}"/><stop offset="1" stop-color="{c}"/></linearGradient>')
    return "<defs>" + s + "</defs>"

def p(d, fill, edge="none", w=1.2, more=""):
    fill = fill if fill[0] == "#" or fill == "none" else f"url(#{fill})"
    return f'<path d="{d}" fill="{fill}" stroke="{edge}" stroke-width="{w}" stroke-linejoin="round" {more}/>'

def line(d, color, w, more='stroke-linecap="round"'): return p(d, "none", color, w, more)
def oval(x, y, rx, ry, fill, edge="none", w=1.2, more=""):
    fill = fill if fill[0] == "#" or fill == "none" else f"url(#{fill})"
    return f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="{ry}" fill="{fill}" stroke="{edge}" stroke-width="{w}" {more}/>'
def at(body, x, y, k=1, turn=0): return f'<g transform="translate({x} {y}) scale({k}) rotate({turn})">{body}</g>'

def ball(color, edge, inside):
    return (oval(23, 23, 21, 21, color, edge, 1.6) + oval(20, 13, 14, 8.5, "#fff", more='opacity=".38"')
            + f'<g fill="#fff">{inside}</g>')

# A square button with a white sign, as Windows XP's own for logging off and turning off
def tile(color, edge, inside):
    return (f'<rect x="2" y="2" width="42" height="42" rx="6" fill="#fff"/><rect x="3.6" y="3.6" width="38.8" height="38.8" rx="4.6" fill="url(#{color})" stroke="{edge}" stroke-width="1"/>'
            + p("M5 24V8Q5 5 8 5H38Q41 5 41 8V14Q20 14 5 24Z", "#fff", more='opacity=".22"') + inside)

PAGE = p("M7 2H31L41 12V45H7Z", "paper", "#5c6c94", 1.6) + p("M31 2L41 12H31Z", "sea", "#3a62b0", 1)
FILM = ('<g transform="rotate(-7 24 26)">' + p("M4 15H44V37H4Z", "dark", "#10141f", 1)
        + p("M10 19H22V33H10Z", "screen") + p("M25 19H37V33H25Z", "screen")
        + line("M6 16.9H43M6 35.1H43", "#fff", 2, 'stroke-dasharray="2.4 2.6"') + "</g>")
def clock(x, y, r):
    k = r / 20
    return at(oval(0, 0, 20, 20, "metal", "#5c6084", 1.6) + oval(0, 0, 15.2, 15.2, "glass", "#6a7098", 1.4)
              + line("M0 -12.6V-10M12.6 0H10M0 12.6V10M-12.6 0H-10", "#f07010", 3, "")
              + line("M0 0L7.6 -6.4", "#20242f", 3.4) + line("M0 0L8.8 2", "#20242f", 2.6) + oval(0, 0, 2.2, 2.2, "#20242f"), x, y, k)

def monitor(inside=""):
    return (oval(24, 41, 13, 4.6, "metal", "#5a5c88", 1.3) + p("M19 32H29L31 41H17Z", "violet", "#5a5c88", 1)
            + p("M3 6Q3 4 5 4H43Q45 4 45 6V32Q45 34 43 34H5Q3 34 3 32Z", "metal", "#5a5c88", 1.5)
            + p("M7 8H41V30H7Z", "screen", "#2a4c9c", 1.2) + inside)

STAR = (p("M23 2L29 16.4L44.6 17.6L32.6 27.6L36.6 43L23 34.6L9.4 43L13.4 27.6L1.4 17.6L17 16.4Z", "gold", "#9a6400", 1.8)
        + p("M23 6.4L26.4 18L10 30L14.6 27L5.6 19.4L18.4 18Z", "#fff", more='opacity=".5"'))
def person(shirt, edge, hair, x, y, k=1):
    return at(p("M-13 23C-13 10 -7 7.6 0 7.6S13 10 13 23C6 25.6 -6 25.6 -13 23Z", shirt, edge, 1.2) + p("M-4 8L0 15L4 8Z", "#fff")
              + oval(0, -2, 9.2, 10.8, "face", "#8a420c", 1) + p("M-9.6 0C-12 -18 11 -20 9.8 -1C8 -5 7 -7.4 4 -8.4C0 -5.4 -6 -5 -7.4 -5Z", hair), x, y, k)
def arrow(d, w=1.6): return p(d, "green", "#085404", w)
GLOBE = (oval(0, 0, 20, 20, "sea", "#06287a", 1.2)
         + p("M-15 -12C-9 -20 0 -21 3 -17C6 -13 0 -12 0 -8C0 -4 -6 -5 -7 0C-8 5 -14 3 -17 -2C-18 -6 -17 -9 -15 -12Z", "green")
         + p("M9 -13C14 -12 19 -5 18.6 2C17 7 12 4 10 0C8 -4 6 -8 9 -13Z", "green") + p("M-5 7C0 4 6 8 5 13C3 18 -2 19 -5 17C-8 14 -9 10 -5 7Z", "green")
         + oval(-5, -10, 10, 6, "#fff", more='opacity=".35"'))
BUBBLE = "M4 20C4 8 14 3 24 3S44 8 44 20C44 30 36 35.6 28 36.4L21 46L19.6 36.4C10 35.4 4 30 4 20Z"
THUMB = (p("M15 21C20 18 22.6 11 23 5.4C23.4 .8 30.6 1.4 31 7.6C31.2 11.6 30.2 15 29 18H39C44.6 18 44.8 23.8 42 25.4C44.4 27.4 43.8 31.6 41 32.6C42.6 34.8 41.4 38.2 38.6 38.8C39.4 41.6 37.4 44 34.4 44H24C20.4 44 18.6 42 15 41.4Z",
           "skin", "#8a420c", 1.5) + line("M34 25.4H41M33.6 32.2H40M33 38.6H38", "#a85414", 1.5)
         + line("M19 22C23 19 25.6 13 26 7.4", "#ffeac0", 2))
CUFF = p("M2 20H14.6V43.6H2Z", "{}", "{}", 1.5) + p("M12.4 20H16V43H12.4Z", "#fff", "#8890b0", .8)
KEY = (p("M31 3a13 13 0 1 1 -6.4 24.3L20.4 31.5V36H16V40.4H11.6V45H3V37.4L20 20.4A13 13 0 0 1 31 3ZM34 9.4a4.2 4.2 0 1 0 .01 0Z", "gold", "#8a5600", 1.8, 'fill-rule="evenodd"')
       + line("M6.4 39L22.6 22.8", "#fff6b8", 2.2) + line("M21.6 15A10 10 0 0 1 30 6.2", "#fffbe0", 2.4))
def gear(teeth, out, root, hole):
    """All teeth are the same: a part of the circle that is a little narrower at its outer end."""
    step, d = 2 * math.pi / teeth, []
    for i in range(teeth):
        for r, a in ((root, -.28), (out, -.18), (out, .18), (root, .28)):
            a = (i + a) * step - math.pi / 2
            d.append(f"{24 + r * math.cos(a):.2f} {24 + r * math.sin(a):.2f}")
    return "M" + "L".join(d) + f"ZM{24 - hole} 24a{hole} {hole} 0 1 0 {2 * hole} 0a{hole} {hole} 0 1 0 {-2 * hole} 0Z"
MIC = (line("M10 20V24C10 42 36 42 36 24V20M23 38V43", "#5a5c88", 3.4) + oval(23, 43.4, 10, 2.8, "metal", "#5a5c88", 1.2)
       + '<rect x="15" y="2" width="16" height="31" rx="8" fill="url(#metal)" stroke="#4a4c78" stroke-width="1.5"/>'
       + line("M16 11H30M16 15H30M16 19H30", "#686c98", 1.5) + p("M15.4 22H30.6V25C30.6 35 15.4 35 15.4 25Z", "violet", "#4a4c78", 1))

ICONS = [
    ("HOME", p("M31 4H37V16H31Z", "roof", "#6a1a04", 1) + p("M21 20L42 15V35L21 45Z", "wall", "#5c78ac", 1.3) + p("M5 21L13 12L21 20V45L5 36Z", "side", "#5c78ac", 1.3)
             + p("M29 27L36 25V37.6L29 41Z", "blue", "#173c9c", 1) + p("M9.6 26L15.6 28.4V35L9.6 32Z", "sea", "#fff", 1.2)
             + p("M12 6L34 3L46 18L23 23Z", "roof", "#7a2004", 1.3) + p("M12 6L23 23L20 24.6L13 14L4 24L1.4 22.6Z", "red", "#7a2004", 1)),
    ("SEARCH", line("M4.6 42.4L18 29", "#7a3a04", 8.6) + line("M4.8 41.6L17.4 29", "#f0963a", 5.6) + line("M4.6 39.8L15.6 28.8", "#ffd49c", 1.8)
               + line("M16 31L20 27", "#70769c", 6, "") + oval(29.6, 17.6, 15, 15, "glass", "#8288b4", 3.6) + oval(29.6, 17.6, 13, 13, "none", "#e8ecfc", 1)
               + p("M20 16C21 9 26 6.4 32 7C28 9 23.6 11 22.4 17Z", "#fff", more='opacity=".95"')),
    ("SIGN_IN", person("shirt", "#1a2878", "hair", 18, 20, 1.16) + at(KEY, 20, 21, .58)),
    ("SIGN_OUT", tile("red", "#8a1400", line("M22 11H11V35H22", "#fff", 4.4, "") + p("M17 20H27V12.6L38.4 23L27 33.4V26H17Z", "#fff"))),
    ("CANCEL", p("M5.6 2.6L12 5.6C15.6 11.4 19.4 15.8 23 19.4C28 13.6 33 9.6 39.4 6L42 9C36 13.6 31.4 18.6 27.4 23.8C32 28.6 37 33.4 43.4 37.4L41 42.6C34 39 28 34 23 29C18.4 34.6 14.6 40 11.6 44.6L4.4 42C8.4 35.6 13 30 18.2 24.2C13 18.6 8.6 11.4 5.6 2.6Z", "cross", "#8c0018", 1.2)
               + line("M8 5.8C12 12.6 17 19 22 23.6M38.6 8.6C33 12.4 28 17 24 21.6", "#ff8c9a", 1.6)),
    ("BACK", ball("green", "#0c5a04", '<path d="M22 9V18H36V28H22V37L8 23Z"/>')),
    ("PAUSE", arrow("M8 4H18V42H8Z") + arrow("M27 4H37V42H27Z") + line("M10.6 6.6V39M29.6 6.6V39", "#c8f8a4", 1.8)),
    ("PLAY", arrow("M9 2.6L41 23L9 43.4Z", 2) + p("M11.6 7L30 18.6C22 18 16 20 11.6 25Z", "#e4ffcc", more='opacity=".75"')),
    ("REPLAY", p("M41.6 24A18.6 18.6 0 1 1 30 6.6L33 1.6L42.4 14.6L26.6 17.6L28.4 12.4A11.8 11.8 0 1 0 34.8 24Z", "green", "#085404", 1.6) + line("M9 30A15 15 0 0 1 22 8.4", "#d0fab0", 1.8)),
    ("FULL", monitor(p("M9 9.4H21L17.4 13L23 18L18.4 22.6L13 17.4L9 21.4ZM39 28.6H27L30.6 25L25 20L29.6 15.4L35 20.6L39 16.6Z", "#fff", "#1c4cb0", .9))),
    ("EXIT_FULL", monitor(p("M13 13H31V26H13Z", "paper", "#1c3c94", 1.3) + p("M13 13H31V17H13Z", "blue", "#1c3c94", 1.3))),
    ("LIKE", CUFF.format("shirt", "#1a2c80") + THUMB),
    ("DISLIKE", '<g transform="matrix(1 0 0 -1 0 47)">' + (CUFF.format("red", "#7c1200") + THUMB) + "</g>"),
    ("SIMILAR", at(PAGE, 15, 0, .68) + at(PAGE + FILM, 0, 12, .74)),
    ("COMMENTS", p(BUBBLE, "bubble", "#8a5400", 1.8) + line("M13 13.4H35M11.6 19.6H36.4M14 25.8H31", "#9a6008", 2.4) + p("M8 15C11 8 18 5.6 25 5.8C18 7.6 12 10 8 15Z", "#fff", more='opacity=".8"')),
    ("NEWEST", clock(23, 23, 21.5)),
    ("SEND", p("M2 11H42V37H2Z", "paper", "#50689c", 1.6) + line("M3 36L17 23M41 36L27 23", "#90a8d0", 1.4) + p("M2 11L22 28L42 11Z", "cloud", "#50689c", 1.6)
             + arrow("M21 28H31V20.6L45 32.6L31 44.6V37H21Z")),
    ("REPLY", p(BUBBLE, "cloud", "#4470b0", 1.8) + arrow("M23 8L8.6 19.6L23 31V24.6C30 24 35 26 38.6 31.6C39 21 33 14.8 23 14.4Z")),
    ("SUBSCRIBE", STAR + arrow("M30 24H37V30.6H44V37.6H37V44.4H30V37.6H23.4V30.6H30Z")),
    ("SUBSCRIBED", STAR + line("M25 33.6L32 41L44 25", "#085404", 8, 'stroke-linecap="butt"') + line("M26.4 35L32 40.8L43 26.4", "#62d438", 4.6, 'stroke-linecap="butt"')),
    ("CHANNEL", person("sweater", "#145014", "fair", 32, 18, .98) + person("shirt", "#1a2878", "hair", 15, 20, 1.02)),
    ("VIDEOS", PAGE + FILM),
    ("OPTIONS", p(gear(8, 22, 16.6, 7.4), "violet", "#44468c", 1.5, 'fill-rule="evenodd"') + oval(24, 24, 12.4, 12.4, "none", "#f0f0ff", 2, 'opacity=".55"')),
    ("INFO", p(BUBBLE, "cloud", "#4878bc", 1.8) + oval(24, 9.6, 3.6, 3.4, "#0c2c90") + p("M18.6 14.6H27V28H30V31H18V28H21V17.6H18.6Z", "#0c2c90")),
    ("OK", p("M4 25L11 19L18.6 28C24 18 31 10 41 3L44 7C34 16 27 27 20.6 43H17C13 35.6 9 30 4 25Z", "green", "#085404", 1.7) + line("M11 22L18.6 31.4C24 21 31 12.6 39 6.6", "#c8f8a4", 1.7)),
    ("SKIP", arrow("M3 6L20 23L3 40Z") + arrow("M19 6L36 23L19 40Z") + arrow("M36 6H43V40H36Z") + line("M5.4 11.6L15 21M21.4 11.6L31 21M38.4 8.6V36", "#d0fab0", 1.7)),
    ("SHORTS", '<rect x="10" y="2" width="27" height="43" rx="4" fill="url(#metal)" stroke="#484a78" stroke-width="1.6"/>' + p("M14 7H33V36H14Z", "screen", "#2a4c9c", 1.3)
               + p("M18 13L30.6 21.4L18 30Z", "#fff", "#1c4cb0", 1.2) + oval(23.5, 40.4, 2.4, 1.8, "violet", "#484a78", .8)),
    ("PLAYLISTS", p("M7 6H40V45H7Z", "paper", "#5c6c94", 1.6) + line("M12 3V9.6M18 3V9.6M24 3V9.6M30 3V9.6M35.6 3V9.6", "#b07a10", 2.6)
                  + line("M21 17H36M21 26.6H36M21 36H36", "#3c4c74", 2.4, "") + arrow("M10.6 12.6L18 17L10.6 21.4Z", 1) + arrow("M10.6 22.2L18 26.6L10.6 31Z", 1) + arrow("M10.6 31.6L18 36L10.6 40.4Z", 1)),
    ("LINK", at(GLOBE, 20, 20, .93) + '<g transform="rotate(-38 32 34)" fill="none"><rect x="16" y="29" width="17" height="10.6" rx="5.3" stroke="#3c3e68" stroke-width="6"/><rect x="29" y="29" width="17" height="10.6" rx="5.3" stroke="#3c3e68" stroke-width="6"/>'
             '<rect x="16" y="29" width="17" height="10.6" rx="5.3" stroke="#d8dcf0" stroke-width="3.2"/><rect x="29" y="29" width="17" height="10.6" rx="5.3" stroke="#f4f6ff" stroke-width="3.2"/></g>'),
    ("LIVE", at(oval(23, 23, 7.6, 7.6, "red", "#8a1400", 1.5) + oval(21, 20.4, 3, 2.4, "#fff", more='opacity=".7"')
             + line("M13 12.6A14.6 14.6 0 0 0 13 33.4M33 12.6A14.6 14.6 0 0 1 33 33.4M6.4 6A24 24 0 0 0 6.4 40M39.6 6A24 24 0 0 1 39.6 40", "#a81400", 5)
             + line("M13 12.6A14.6 14.6 0 0 0 13 33.4M33 12.6A14.6 14.6 0 0 1 33 33.4M6.4 6A24 24 0 0 0 6.4 40M39.6 6A24 24 0 0 1 39.6 40", "#ff6438", 2.6), 2.6, 2.6, .88)),
    ("PODCASTS", MIC),
    ("DOWNLOAD", p("M2 30L10 23H38L45 30V41Q45 43 43 43H4Q2 43 2 41Z", "metal", "#4a4c70", 1.6) + p("M2.8 31H44.2V41.4H2.8Z", "metal", "#4a4c70", 1) + p("M8 37.6H28V39.6H8Z", "#484a68") + oval(37.4, 38, 2.2, 2, "#50e830", "#1c6c10", .8)
                 + arrow("M17 2H29V14H37.6L23 30L8.4 14H17Z", 1.8) + line("M19.4 4.4V16H13.6", "#d0fab0", 1.8)),
    ("HISTORY", clock(26, 25, 19) + p("M3 3L7.6 7.8C14 1.6 24 .6 31 4.6L27.6 10.6C22 8 16.6 9 12.6 12.8L17.6 18L2 20.4Z", "green", "#085404", 1.6)),
    ("SUBTITLES", monitor(p("M10 19.6H38V28.6H10Z", "#101828") + line("M13 22.4H35M17 26H31", "#fff", 2.2, ""))),
]

def render(body, size, place=""):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 48">{defs()}<g transform="{place}">{body}</g></svg>'
    png = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size)], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    return Image.open(io.BytesIO(png)).convert("RGBA")

ROOM = (.6, .6, 43.6, 43.2)            # for the drawing itself. The rest is for its shadow, which must not be cut off

def draw(body, size):
    # Where the drawing begins and ends, also outside of the 48 x 48 units
    k = 480 / 96
    l, t, r, b = render(body, 480, "translate(12 12) scale(.5)").getchannel("A").point(lambda a: 255 if a > 20 else 0).getbbox()
    l, t, r, b = [(v / k / 2 - 12) * 2 for v in (l, t, r, b)]
    scale = min(1, (ROOM[2] - ROOM[0]) / (r - l), (ROOM[3] - ROOM[1]) / (b - t))
    x = min(max(l * scale, ROOM[0]), ROOM[2] - (r - l) * scale) - l * scale
    y = min(max(t * scale, ROOM[1]), ROOM[3] - (b - t) * scale) - t * scale
    im = render(body, size, f"translate({x:.3f} {y:.3f}) scale({scale:.4f})")
    # The soft shadow at the lower right that all of Windows XP's icons have
    dark = Image.new("L", im.size, 0)
    dark.paste(im.getchannel("A"), (size // 30, size // 26))
    dark = dark.filter(ImageFilter.GaussianBlur(size / 48)).point(lambda a: a * 48 // 100)
    under = Image.merge("RGBA", [Image.new("L", im.size, 12)] * 2 + [Image.new("L", im.size, 30), dark])
    return Image.alpha_composite(under, im)

def premultiplied(im):
    a = np.asarray(im).astype(float)
    a[..., :3] *= a[..., 3:] / 255
    return a

if __name__ == "__main__":
    out, show = b"", Image.new("RGB", (len(ICONS) * 20 + 4, 24), "#ece9d8")
    big = Image.new("RGB", (9 * 110, 4 * 110 + 30), "#ece9d8")
    for i, (name, body) in enumerate(ICONS):
        large = premultiplied(draw(body, SIZE * 4))
        out += large.round().astype("uint8")[..., [2, 1, 0, 3]].tobytes()
        a = large.reshape(SIZE, 4, SIZE, 4, 4).mean(axis=(1, 3)).round().astype("uint8")
        if len(sys.argv) > 1:
            s = a.astype(float)
            s = (s[..., :3] + np.array([236, 233, 216]) * (1 - s[..., 3:] / 255)).round().astype("uint8")
            show.paste(Image.fromarray(s), (4 + i * 20, 4))
            big.paste(Image.fromarray(s).resize((96, 96), 0), (7 + i % 9 * 110, 7 + i // 9 * 110))
    with open(os.path.join(HERE, "..", "icons.bin"), "wb") as f:
        c = zlib.compressobj(9, zlib.DEFLATED, -15)
        f.write(c.compress(out) + c.flush())
    if len(sys.argv) > 1:          # a picture of all of them, to look at
        big.paste(show, (0, 4 * 110))
        big.save(sys.argv[1])
    print(len(ICONS), "icons")
