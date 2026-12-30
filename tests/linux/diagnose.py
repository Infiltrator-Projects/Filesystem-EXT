# SPDX-License-Identifier: GPL-3.0-or-later
"""Print only EXT structural fields from the generated Linux test disk."""
import struct
import sys
from pathlib import Path
disk = Path(sys.argv[1]).read_bytes()
def unpack(p, f):
    return struct.unpack_from('<'+f, disk, p)
nodes, blocks, bh, nb, ih, ni, first = unpack(1024, '7I')
print("super", nodes, blocks, bh, nb, ih, ni, first)
free = set()
for name, head, size, base in [('nodes', ih, 64, 2048-64), ('blocks', bh, 1024, 0)]:
    seen = set()
    while head and head not in seen:
        p = base+head*size
        n, = unpack(p, 'I')
        if n>size//4-2:
            print(name, 'bad header',head,n)
            break
        seen.add(head)
        seen.update(unpack(p+4,str(n)+'I'))
        head, = unpack(p+size-4,'I')
    print(name, 'free', len(seen), 'terminal',head)
    if name=='nodes':
        free = seen
for i in range(1,min(100,nodes+1)):
    if i in free:
        continue
    mode, uid, length, time, gid, links, *data = unpack(2048+64*(i-1),'HHIIHH12I')
    print(i,oct(mode),length,links,data)
    if mode>>12 == 4:
        p=data[0]*1024
        end=p+min(length,1024)
        while p+8<=end:
            number, span, size = unpack(p,'IHH')
            print(" ",number,span,size,disk[p+8:p+8+min(255,size)])
            if span<8:
                break
            p+=span
