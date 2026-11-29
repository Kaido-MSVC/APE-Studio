"""APE Studio 應用程式圖示產生器（自行繪製，只用 Python 標準函式庫）。

用法：python -I tools/icon/make-icon.py <輸出資料夾>
產生 app.ico（16～256 px，PNG 壓縮）與 app-256.png。圖形：主題色（#2563c9）漸層圓角方塊上的白色波形。
"""

import struct
import sys
import zlib
from pathlib import Path

SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
SS = 4  # 超取樣倍數（反鋸齒）

TOP = (0x3B, 0x7B, 0xE0)
BOTTOM = (0x1E, 0x4C, 0xA6)


def rounded_rect_inside(x, y, x0, y0, x1, y1, r):
    """點 (x, y) 是否在圓角矩形內。"""
    if x < x0 or x > x1 or y < y0 or y > y1:
        return False
    cx = min(max(x, x0 + r), x1 - r)
    cy = min(max(y, y0 + r), y1 - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def bars_for(size):
    """波形：(中心 x 比例, 高度比例)。小尺寸用 3 條以保持清晰。"""
    if size <= 24:
        return [(0.30, 0.34), (0.50, 0.60), (0.70, 0.34)], 0.13
    return [(0.22, 0.26), (0.36, 0.48), (0.50, 0.64), (0.64, 0.42), (0.78, 0.24)], 0.085


def render(size):
    n = size * SS
    margin = n * (0.04 if size >= 32 else 0.0)
    radius = n * 0.22
    bars, bar_w = bars_for(size)
    pixels = bytearray()
    for py in range(size):
        pixels.append(0)  # PNG 每列的 filter byte
        for px in range(size):
            bg = 0
            fg = 0
            for sy in range(SS):
                y = py * SS + sy + 0.5
                for sx in range(SS):
                    x = px * SS + sx + 0.5
                    if not rounded_rect_inside(x, y, margin, margin, n - margin, n - margin, radius):
                        continue
                    bg += 1
                    for cx, h in bars:
                        w = bar_w * n
                        half = h * n / 2
                        if rounded_rect_inside(x, y, cx * n - w / 2, n / 2 - half, cx * n + w / 2, n / 2 + half, w / 2):
                            fg += 1
                            break
            total = SS * SS
            if bg == 0:
                pixels += b"\0\0\0\0"
                continue
            t = py / max(1, size - 1)
            base = [round(TOP[i] + (BOTTOM[i] - TOP[i]) * t) for i in range(3)]
            k = fg / bg
            rgb = [round(base[i] + (255 - base[i]) * k) for i in range(3)]
            pixels += bytes(rgb + [round(255 * bg / total)])
    return png(size, bytes(pixels))


def png(size, raw):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def ico(images):
    out = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    for size, data in images:
        dim = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in images:
        out += data
    return out


def main():
    target = Path(sys.argv[1])
    target.mkdir(parents=True, exist_ok=True)
    images = [(s, render(s)) for s in SIZES]
    (target / "app.ico").write_bytes(ico(images))
    (target / "app-256.png").write_bytes(images[-1][1])


if __name__ == "__main__":
    main()
