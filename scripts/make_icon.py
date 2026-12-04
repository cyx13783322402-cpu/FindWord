"""Generate a native pixel icon without an external drawing dependency."""
import struct
from pathlib import Path
sizes = [16, 32, 48, 64]
images = []
for n in sizes:
    pixels = bytearray()
    for y in range(n-1, -1, -1):
        for x in range(n):
            u, v = x/n, y/n
            inside = .10 <= u < .9 and .1 <= v < .9
            spine = .46 <= u < .52 and .22 <= v < .8
            book = .22 <= u < .8 and .22 <= v < .8
            line = book and (.35 < v < .40 or .50 < v < .55 or .65 < v < .70) and not spine
            color = (245, 248, 250, 255) if spine or line else (116, 91, 34, 255) if inside else (0, 0, 0, 0)
            pixels.extend(color)
    mask = bytes(((n+31)//32)*4*n)
    header = struct.pack('<IiiHHIIIIII', 40, n, n*2, 1, 32, 0, len(pixels), 0, 0, 0, 0)
    images.append(header + pixels + mask)
offset = 6+16*len(sizes)
table = bytearray(struct.pack('<HHH', 0, 1, len(sizes)))
for n, data in zip(sizes, images):
    table.extend(struct.pack('<BBBBHHII', n, n, 0, 0, 1, 32, len(data), offset))
    offset += len(data)
Path('src/app.ico').write_bytes(table + b''.join(images))
