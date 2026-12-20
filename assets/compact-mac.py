"""Losslessly shrink the generated macOS icon resources (requires Pillow)."""
from io import BytesIO
from pathlib import Path
import struct
from PIL import Image

ASSETS = Path(__file__).resolve().parent
HEADER = struct.Struct(">4sI")


def compact_png(data):
    with Image.open(BytesIO(data)) as original:
        rgba = original.convert("RGBA")
    before = rgba.tobytes()
    best = data

    def try_png(image, **options):
        nonlocal best
        out = BytesIO()
        image.save(out, format="PNG", optimize=True, **options)
        candidate = out.getvalue()
        if len(candidate) < len(best):
            with Image.open(BytesIO(candidate)) as decoded:
                if decoded.size == rgba.size and decoded.convert("RGBA").tobytes() == before:
                    best = candidate

    try_png(rgba.convert("LA"))
    distinct = rgba.getcolors(256)
    if distinct:
        palette = sorted(color for _, color in distinct)
        indices = {color: i for i, color in enumerate(palette)}
        indexed = Image.new("P", rgba.size)
        indexed.putpalette([x for color in palette for x in color[:3]])
        pixels = rgba.get_flattened_data() if hasattr(rgba, "get_flattened_data") else rgba.getdata()
        indexed.putdata([indices[pixel] for pixel in pixels])
        try_png(indexed, transparency=bytes(color[3] for color in palette))
    return best


def compact_icns(data):
    if HEADER.unpack_from(data) != (b"icns", len(data)):
        raise ValueError("Invalid ICNS file header")
    chunks = []
    pos = HEADER.size
    while pos < len(data):
        kind, size = HEADER.unpack_from(data, pos)
        if size < HEADER.size or pos + size > len(data):
            raise ValueError("Invalid ICNS chunk size")
        payload = data[pos + HEADER.size:pos + size]
        if payload.startswith(b"\x89PNG\r\n\x1a\n"):
            payload = compact_png(payload)
        chunks.append(HEADER.pack(kind, HEADER.size + len(payload)) + payload)
        pos += size
    body = b"".join(chunks)
    return HEADER.pack(b"icns", len(body) + HEADER.size) + body


if __name__ == "__main__":
    for name in ("icon.icns", "tray-on.png", "tray-off.png"):
        path = ASSETS / name
        before = path.read_bytes()
        after = (compact_icns if path.suffix == ".icns" else compact_png)(before)
        if after != before:
            path.write_bytes(after)
        print(f"{name}: {len(before)} -> {len(after)} bytes")
