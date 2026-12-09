# Builds a Windows .ico from PNG files (PNG-compressed entries, Windows Vista and later).
import struct, sys
out, pngs = sys.argv[1], sys.argv[2:]
entries = []
for p in pngs:
    data = open(p, 'rb').read()
    w, h = struct.unpack('>II', data[16:24])
    entries.append((w, h, data))
entries.sort(key=lambda e: e[0])
header = struct.pack('<HHH', 0, 1, len(entries))
offset = 6 + 16 * len(entries)
dir_ = b''
body = b''
for w, h, data in entries:
    dir_ += struct.pack('<BBBBHHII', w % 256, h % 256, 0, 0, 1, 32, len(data), offset + len(body))
    body += data
open(out, 'wb').write(header + dir_ + body)
print(out, [e[0] for e in entries])
