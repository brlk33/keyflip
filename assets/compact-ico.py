"""Losslessly repack PNG-compressed Windows icons without changing PNG format."""
from io import BytesIO
from pathlib import Path
import struct
import zlib
from PIL import Image

ASSETS = Path(__file__).resolve().parent
ICO_HEAD = struct.Struct("<HHH")
ICO_ITEM = struct.Struct("<BBBBHHII")
PNG_SIG = b"\x89PNG\r\n\x1a\n"


def png_chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def paeth(a, b, c):
    p = a + b - c
    x, y, z = abs(p - a), abs(p - b), abs(p - c)
    return a if x <= y and x <= z else b if y <= z else c


def compact_png(data):
    with Image.open(BytesIO(data)) as opened:
        src = opened.convert("RGBA")
    if not data.startswith(PNG_SIG) or data[12:16] != b"IHDR":
        return data
    # Keep exactly the current container format (8-bit RGBA, no interlace).
    header = data[16:29]
    if header[8:] != bytes((8, 6, 0, 0, 0)):
        return data
    # Do not silently drop color management or any other ancillary chunks.
    at = 8
    while at < len(data):
        n = struct.unpack_from(">I", data, at)[0]
        if data[at+4:at+8] not in (b"IHDR", b"IDAT", b"IEND"):
            return data
        at += n + 12
    raw = src.tobytes()
    width = src.width * 4
    prev = bytes(width)
    rows = []
    for pos in range(0, len(raw), width):
        row = raw[pos:pos+width]
        left = b"\0"*4 + row[:-4]
        diag = b"\0"*4 + prev[:-4]
        filters = [bytes((i,)) + values for i, values in enumerate((
            row,
            bytes((x-a)&255 for x,a in zip(row,left)),
            bytes((x-b)&255 for x,b in zip(row,prev)),
            bytes((x-((a+b)//2))&255 for x,a,b in zip(row,left,prev)),
            bytes((x-paeth(a,b,c))&255 for x,a,b,c in zip(row,left,prev,diag)),
        ))]
        rows.append(filters)
        prev = row
    streams = [b"".join(row[i] for row in rows) for i in range(5)]
    streams.append(b"".join(min(row, key=lambda x: sum(min(v, 256-v) for v in x[1:])) for row in rows))
    best = data
    for stream in streams:
        compressed = zlib.compress(stream, 9)
        candidate = PNG_SIG + png_chunk(b"IHDR", header) + png_chunk(b"IDAT", compressed) + png_chunk(b"IEND", b"")
        if len(candidate) < len(best):
            best = candidate
    with Image.open(BytesIO(best)) as decoded:
        if decoded.size != src.size or decoded.convert("RGBA").tobytes() != raw:
            raise ValueError("PNG repack changed the pixels")
    return best


def compact_ico(data):
    reserved, kind, count = ICO_HEAD.unpack_from(data)
    if reserved or kind != 1:
        raise ValueError("Invalid ICO header")
    entries, images = [], []
    offset = ICO_HEAD.size + count * ICO_ITEM.size
    for i in range(count):
        fields = ICO_ITEM.unpack_from(data, ICO_HEAD.size + i * ICO_ITEM.size)
        length, start = fields[-2:]
        body = data[start:start+length]
        if len(body) != length:
            raise ValueError("Truncated ICO image")
        packed = compact_png(body) if body.startswith(PNG_SIG) else body
        entries.append(ICO_ITEM.pack(*fields[:-2], len(packed), offset))
        images.append(packed)
        offset += len(packed)
    return data[:ICO_HEAD.size]+b"".join(entries+images)


if __name__ == "__main__":
    for path in sorted(ASSETS.glob("*.ico")):
        before = path.read_bytes()
        after = compact_ico(before)
        if len(after) < len(before):
            path.write_bytes(after)
        print(f"{path.name}: {len(before)} -> {min(len(after),len(before))} bytes")
