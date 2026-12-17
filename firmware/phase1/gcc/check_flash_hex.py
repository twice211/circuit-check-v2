"""Validate Intel HEX and refuse any S2 touch byte outside Flash sectors 0..3."""
from pathlib import Path
import struct


def verify_local_touch_hex(path, limit=0x08010000):
    base = 0
    data = {}
    seen_end = False
    first = 0x08000000
    if limit not in (0x08010000,0x08020000): raise ValueError("unapproved Flash bound")
    for line in Path(path).read_text(encoding="ascii").splitlines():
        if seen_end or not line.startswith(":"):
            raise ValueError("data after EOF or malformed HEX record")
        record = bytes.fromhex(line[1:])
        if len(record) < 5 or len(record) != record[0]+5 or sum(record) & 255:
            raise ValueError("invalid HEX record length/checksum")
        n, offset, kind = struct.unpack(">BHB", record[:4])
        payload = record[4:-1]
        if kind == 0 and n and offset + n <= 65536:
            start = base + offset
            if start < first or start+n > limit:
                raise ValueError("Image exceeds this target's checked Flash sectors")
            for i, b in enumerate(payload, start):
                if i in data:
                    raise ValueError("overlapping HEX data records")
                data[i] = b
        elif kind in (2,4) and n == 2 and offset == 0:
            base = int.from_bytes(payload,"big") << (4 if kind == 2 else 16)
        elif kind in (3,5) and n == 4 and offset == 0:
            pass
        elif kind == 1 and n == 0 and offset == 0:
            seen_end = True
        else:
            raise ValueError("unexpected Intel HEX record")
    if not seen_end or any((first+i) not in data for i in range(8)):
        raise ValueError("missing HEX EOF or STM32 vector")
    sp, pc = struct.unpack("<II", bytes(data[first+i] for i in range(8)))
    if sp != 0x20020000 or not pc&1 or pc&~1 not in data:
        raise ValueError("invalid startup vector")
    return max(data)+1-first
