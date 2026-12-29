import math
import struct
import zlib

def make_png(size, draw_pixel):
    raw = bytearray()
    for y in range(size):
        raw.append(0)  # filter byte
        for x in range(size):
            r, g, b, a = draw_pixel(x, y, size)
            raw.extend((r, g, b, a))

    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")

def rounded_rect_sdf(px, py, cx, cy, hw, hh, rad):
    qx = abs(px - cx) - (hw - rad)
    qy = abs(py - cy) - (hh - rad)
    return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - rad

def draw_icon(x, y, size):
    u = (x + 0.5) / size
    v = (y + 0.5) / size

    # Outer teal rounded square background
    d_bg = rounded_rect_sdf(u, v, 0.5, 0.5, 0.46, 0.46, 0.18)
    if d_bg > 0.015:
        return (0, 0, 0, 0)

    # Anti-alias alpha
    alpha = 255
    if d_bg > -0.015:
        alpha = int(max(0, min(255, (0.015 - d_bg) / 0.03 * 255)))

    # Gradient teal background
    bg_r = int(15 + 14 * v)
    bg_g = int(76 + 34 * (1 - v))
    bg_b = int(92 + 30 * (1 - v))

    # Crisp white paper sheet inside
    d_doc = rounded_rect_sdf(u, v, 0.46, 0.50, 0.25, 0.30, 0.04)
    if d_doc <= 0.0:
        r, g, b = 250, 252, 253
        # Horizontal text lines on paper (teal/slate)
        for ly, lx2 in [(0.34, 0.62), (0.44, 0.62), (0.54, 0.56), (0.64, 0.50)]:
            if abs(v - ly) < 0.022 and 0.29 <= u <= lx2:
                r, g, b = 15, 76, 92
        # Red PDF accent badge at bottom right of paper
        d_badge = rounded_rect_sdf(u, v, 0.66, 0.68, 0.17, 0.11, 0.04)
        if d_badge <= 0.0:
            r, g, b = 217, 83, 79
            # Subtle white stripe accent inside badge
            if abs(v - 0.68) < 0.018 and 0.55 <= u <= 0.77:
                r, g, b = 255, 255, 255
        return (r, g, b, alpha)

    # Red PDF badge overhanging outside right edge of paper
    d_badge = rounded_rect_sdf(u, v, 0.66, 0.68, 0.17, 0.11, 0.04)
    if d_badge <= 0.0:
        r, g, b = 217, 83, 79
        if abs(v - 0.68) < 0.018 and 0.55 <= u <= 0.77:
            r, g, b = 255, 255, 255
        return (r, g, b, alpha)

    # Gold/amber pen accent corner
    d_pen = rounded_rect_sdf(u, v, 0.72, 0.28, 0.08, 0.08, 0.04)
    if d_pen <= 0.0:
        return (245, 190, 65, alpha)

    return (bg_r, bg_g, bg_b, alpha)

def build_ico(out_path, sizes=(16, 32, 48, 64, 256)):
    pngs = [make_png(s, draw_icon) for s in sizes]
    header = struct.pack("<HHH", 0, 1, len(sizes))
    entries = bytearray()
    offset = 6 + 16 * len(sizes)
    for s, data in zip(sizes, pngs):
        w = 0 if s == 256 else s
        h = 0 if s == 256 else s
        entries.extend(struct.pack("<BBBBHHII", w, h, 0, 0, 1, 32, len(data), offset))
        offset += len(data)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(entries)
        for data in pngs:
            f.write(data)
    print(f"Created {out_path} ({offset} bytes)")

if __name__ == "__main__":
    build_ico("/home/antigravity/win8-exe/app.ico")
