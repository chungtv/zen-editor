import struct, sys
out, pngs = sys.argv[1], sys.argv[2:]
data = [open(p,'rb').read() for p in pngs]
head = struct.pack('<HHH', 0, 1, len(data))
offset = 6 + 16*len(data)
entries = b''
for d in data:
    w = struct.unpack('>I', d[16:20])[0]
    entries += struct.pack('<BBBBHHII', w % 256, w % 256, 0, 0, 1, 32, len(d), offset)
    offset += len(d)
open(out,'wb').write(head + entries + b''.join(data))
