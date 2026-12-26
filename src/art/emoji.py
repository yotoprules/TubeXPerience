#!/usr/bin/env python3
"""Packs the emoji into emoji.bin, which becomes part of the program.

    npm pack emoji-datasource-google@16.0.0     (Google's Noto emoji, Apache License 2.0)
    python3 emoji.py <unpacked package folder>

Format, all numbers 16 bit, little endian:
    count
    count + 1 starts of the texts, in characters
    the texts in UTF-16, sorted, without U+FE0F
    count + 1 starts of the pictures, in bytes and 32 bit each
    the pictures in the same order, each packed with deflate by itself:
        16 colors (premultiplied BGRA), 32 x 32 pixels of 4 bits, high half first
emoji.h makes the size from it that the screen needs, 16 x 16 at 100%.
"""
import json, os, struct, sys, zlib
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE, COLORS = 32, 16
np.random.seed(1)

def utf16(code):
    s = "".join(chr(int(c, 16)) for c in code.split("-") if c != "FE0F").encode("utf-16-le")
    return struct.unpack("<%dH" % (len(s) // 2), s)

def reduce(p):
    """The 16 colors that fit each picture best (k-means). p: pictures, pixels, 4"""
    n, m, _ = p.shape
    colors = np.zeros((n, COLORS, 4), "float32")
    near = np.full((n, m), 1e9, "float32")
    pick = np.zeros(n, int)                          # the first is transparent, as the corner of nearly all
    for k in range(COLORS):                          # then always the pixel that is still furthest off
        colors[:, k] = p[np.arange(n), pick]
        near = np.minimum(near, ((p - colors[:, k, None]) ** 2).sum(-1))
        pick = near.argmax(1)
    for _ in range(14):
        d = ((p[:, :, None] - colors[:, None]) ** 2).sum(-1)
        best = d.argmin(-1)
        for k in range(COLORS):
            w = (best == k)[..., None]
            c = w.sum(1)
            colors[:, k] = np.where(c > 0, (p * w).sum(1) / np.maximum(c, 1), colors[:, k])
    colors = colors.round()
    d = ((p[:, :, None] - colors[:, None]) ** 2).sum(-1)
    return colors.astype("uint8"), d.argmin(-1), d.min(-1).mean()

def main():
    src = sys.argv[1]
    sheet = Image.open(src + "/img/google/sheets/64.png").convert("RGBA")
    found = {}
    for e in json.load(open(src + "/emoji.json")):
        for v in [e] + list(e.get("skin_variations", {}).values()):
            if v["has_img_google"]: found[utf16(v["unified"])] = (v["sheet_x"] * 66 + 1, v["sheet_y"] * 66 + 1)
    texts = sorted(found)
    pics = np.zeros((len(texts), SIZE * SIZE, 4), "float32")
    for i, t in enumerate(texts):
        x, y = found[t]
        a = np.asarray(sheet.crop((x, y, x + 64, y + 64))).astype("float32")
        a[..., :3] *= a[..., 3:] / 255
        im = Image.fromarray(a.round().astype("uint8"), "RGBA").resize((SIZE, SIZE), Image.LANCZOS)
        b = np.asarray(im).astype("float32")
        b[..., :3] = np.minimum(b[..., :3], b[..., 3:])
        pics[i] = b.reshape(-1, 4)
    out = struct.pack("<H", len(texts))
    at, starts = 0, [0]
    for t in texts: at += len(t); starts.append(at)
    out += struct.pack("<%dH" % len(starts), *starts)
    out += b"".join(struct.pack("<%dH" % len(t), *t) for t in texts)
    off, pictures, places = 0, b"", [0]
    for i in range(0, len(texts), 100):
        colors, index, d = reduce(pics[i:i + 100])
        off += d * len(colors)
        for c, x in zip(colors, index):
            z = zlib.compressobj(9, zlib.DEFLATED, -15)
            pictures += z.compress(c[:, [2, 1, 0, 3]].tobytes() + (x[0::2] << 4 | x[1::2]).astype("uint8").tobytes()) + z.flush()
            places.append(len(pictures))
    out += struct.pack("<%dI" % len(places), *places) + pictures
    open(os.path.join(HERE, "..", "emoji.bin"), "wb").write(out)
    print(len(texts), "emoji,", len(out), "bytes, longest", max(map(len, texts)), "error", (off / len(texts) / 4) ** .5)

main()
