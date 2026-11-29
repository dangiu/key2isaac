# Draws key2isaac's pixel-art branding (original art) and writes, next to this script:
#   icon-16.png, icon-32.png, icon-256.png   the icon (16 is drawn separately; the rest scale 32)
#   key2isaac.ico                            16, 32, 48, 64, 128, 256 (built into key2isaac.exe)
#   banner.png                               the README banner
# Run:  python assets/branding/make_branding.py   (standard library only)
import os
import struct
import zlib

OUT = (26, 18, 16)        # outline, near-black brown
CAP_SIDE = (74, 58, 51)   # keycap sides
CAP_TOP = (110, 92, 80)   # keycap top face
CAP_HI = (146, 126, 110)  # keycap highlight
BONE = (236, 224, 196)    # light legend / text
BONE_SH = (190, 172, 140)
GOLD = (242, 186, 64)
GOLD_SH = (176, 120, 32)
GOLD_HI = (255, 236, 150)

HERE = os.path.dirname(os.path.abspath(__file__))


class Canvas:
    def __init__(self, w, h, fill=None):
        self.w, self.h = w, h
        self.px = [[fill] * w for _ in range(h)]

    def put(self, pts, color):
        for x, y in pts:
            if 0 <= x < self.w and 0 <= y < self.h:
                self.px[y][x] = color

    def outline(self, pts):
        """A 1-pixel dark outline around a shape (also inside its holes)."""
        s = set(pts)
        ring = {(x + dx, y + dy) for x, y in s for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - s
        self.put(ring, OUT)

    def shade(self, pts, base, hi, sh):
        s = set(pts)
        self.put(s, base)
        self.put([(x, y) for x, y in s if (x, y - 1) not in s], hi)
        self.put([(x, y) for x, y in s if (x, y + 1) not in s], sh)


def rect(x0, y0, w, h):
    return [(x, y) for y in range(y0, y0 + h) for x in range(x0, x0 + w)]


def bitmap(rows, x0, y0, scale=1, mark="#"):
    pts = []
    for gy, row in enumerate(rows):
        for gx, ch in enumerate(row):
            if ch == mark:
                pts += rect(x0 + gx * scale, y0 + gy * scale, scale, scale)
    return pts


def ring(cx, cy, r_out, r_in):
    r = int(r_out) + 1
    return [(x, y) for y in range(cy - r, cy + r + 1) for x in range(cx - r, cx + r + 1)
            if r_in ** 2 <= (x - cx + 0.5) ** 2 + (y - cy + 0.5) ** 2 <= r_out ** 2]


def keycap(c, x0, y0, w, h, face_inset_bottom=4):
    corners = {(x0, y0), (x0 + w - 1, y0), (x0, y0 + h - 1), (x0 + w - 1, y0 + h - 1)}
    body = [p for p in rect(x0, y0, w, h) if p not in corners]
    c.put(body, CAP_SIDE)
    c.put(rect(x0 + 2, y0 + 1, w - 4, h - 1 - face_inset_bottom), CAP_TOP)
    c.put(rect(x0 + 2, y0 + 1, w - 4, 1), CAP_HI)
    c.put(rect(x0 + 2, y0 + 1, 1, h - 1 - face_inset_bottom), CAP_HI)
    c.outline(body)


# ---- Glyphs ----------------------------------------------------------------------------------

TWO = [".###.", "#...#", "....#", "...##", "..##.", ".##..", "#####"]
TWO_SMALL = ["###", "..#", "###", "#..", "###"]  # 3x5, for the 16 px icon

LOWER = {
    "k": ["#....", "#....", "#..#.", "#.#..", "##...", "#.#..", "#..#."],
    "e": [".....", ".....", ".###.", "#...#", "#####", "#....", ".###."],
    "y": [".....", ".....", "#...#", "#...#", ".####", "....#", ".###."],
    "i": ["..#..", ".....", ".##..", "..#..", "..#..", "..#..", ".###."],
    "s": [".....", ".....", ".####", "#....", ".###.", "....#", "####."],
    "a": [".....", ".....", ".###.", "....#", ".####", "#...#", ".####"],
    "c": [".....", ".....", ".###.", "#....", "#....", "#...#", ".###."],
}
UPPER = {
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "D": ["####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "N": ["#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    " ": [".....", ".....", ".....", ".....", ".....", ".....", "....."],
}


# ---- The icon --------------------------------------------------------------------------------

def icon32():
    c = Canvas(32, 32)
    keycap(c, 1, 1, 24, 22)
    legend = bitmap(TWO, 7, 3, 2)
    c.put([(x + 1, y + 1) for x, y in legend], BONE_SH)
    c.put(legend, BONE)
    # the key: bow (a ring) on the left, shaft with two teeth to the right
    cx, cy, r = 14, 24, 4
    key = ring(cx, cy, r + 0.6, r - 1.6) + rect(cx + r, cy - 1, 13, 3) \
        + rect(cx + r + 8, cy + 2, 2, 3) + rect(cx + r + 11, cy + 2, 2, 2)
    c.shade(key, GOLD, GOLD_HI, GOLD_SH)
    c.outline(key)
    return c


def icon16():
    c = Canvas(16, 16)
    keycap(c, 1, 1, 12, 10, face_inset_bottom=3)
    c.put(bitmap(TWO_SMALL, 6, 3), BONE)
    # at this size the key is flat gold: a square bow with a hole, a 1-pixel shaft, two teeth
    key = bitmap(["GGG........",
                  "G.GGGGGGGGG",
                  "GGG....G.G."], 3, 11, mark="G")
    c.put(key, GOLD)
    c.put([(3, 13), (4, 13), (5, 13)], GOLD_SH)
    c.put([(3, 11), (4, 11)], GOLD_HI)
    c.outline(key)
    return c


# ---- The banner ------------------------------------------------------------------------------

def text(c, s, x, y, font, scale, color, shadow=None, spacing=1):
    pts = []
    for ch in s:
        rows = font[ch]
        pts += bitmap(rows, x, y, scale)
        x += (len(rows[0]) + spacing) * scale
    if shadow:
        c.put([(px + scale, py + scale) for px, py in pts], shadow)
    c.put(pts, color)
    return pts, x


def banner():
    w, h = 240, 48
    c = Canvas(w, h)
    # floor: dark tiles with a faint seam every 8 pixels
    for y in range(h):
        for x in range(w):
            seam = x % 16 == 0 or y % 16 == 0
            c.px[y][x] = (34, 26, 24) if seam else ((44, 34, 31) if (x // 16 + y // 16) % 2 else (41, 32, 29))
    ic = icon32()
    for y in range(32):
        for x in range(32):
            if ic.px[y][x]:
                c.px[8 + y][8 + x] = ic.px[y][x]

    # title: "key" + a big gold "2" + "isaac"
    title_y, scale = 9, 2
    pts, x = text(c, "key", 50, title_y + 7, LOWER, scale, BONE, shadow=OUT)
    c.outline(pts)
    two = bitmap(TWO, x + 1, title_y, 3)
    c.shade(two, GOLD, GOLD_HI, GOLD_SH)
    c.outline(two)
    pts, _ = text(c, "isaac", x + 1 + 5 * 3 + 4, title_y + 7, LOWER, scale, BONE, shadow=OUT)
    c.outline(pts)

    sub, _ = text(c, "ONE KEYBOARD PER PLAYER", 50, 35, UPPER, 1, GOLD)
    return c


# ---- Output ----------------------------------------------------------------------------------

def scale_rgba(c, s):
    rows = []
    for y in range(c.h * s):
        src = c.px[y // s]
        rows.append([src[x // s] + (255,) if src[x // s] else (0, 0, 0, 0) for x in range(c.w * s)])
    return rows


def png_bytes(rows):
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(v for px in r for v in px) for r in rows)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def dib_bytes(rows):
    """An icon image as a 32-bit DIB (BITMAPINFOHEADER, BGRA bottom-up, then the AND mask)."""
    h, w = len(rows), len(rows[0])
    header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for r, g, b, a in row)
    mask_stride = ((w + 31) // 32) * 4
    mask = b""
    for row in reversed(rows):
        bits = bytearray(mask_stride)
        for x, px in enumerate(row):
            if px[3] == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bytes(bits)
    return header + pixels + mask


def write_ico(path, images):
    """images: list of RGBA rows; 256 is stored as PNG, the rest as DIBs."""
    entries, blobs = [], []
    offset = 6 + 16 * len(images)
    for rows in images:
        size = len(rows)
        blob = png_bytes(rows) if size >= 256 else dib_bytes(rows)
        entries.append(struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(blob), offset))
        blobs.append(blob)
        offset += len(blob)
    with open(path, "wb") as f:
        f.write(struct.pack("<HHH", 0, 1, len(images)) + b"".join(entries) + b"".join(blobs))


def main():
    small, big = icon16(), icon32()
    sizes = {16: scale_rgba(small, 1), 32: scale_rgba(big, 1), 48: scale_rgba(small, 3),
             64: scale_rgba(big, 2), 128: scale_rgba(big, 4), 256: scale_rgba(big, 8)}
    for size in (16, 32, 256):
        open(os.path.join(HERE, f"icon-{size}.png"), "wb").write(png_bytes(sizes[size]))
    write_ico(os.path.join(HERE, "key2isaac.ico"), [sizes[s] for s in (16, 32, 48, 64, 128, 256)])
    open(os.path.join(HERE, "banner.png"), "wb").write(png_bytes(scale_rgba(banner(), 4)))
    print("wrote icon-16.png, icon-32.png, icon-256.png, key2isaac.ico, banner.png")


if __name__ == "__main__":
    main()
