"""Build local word costs and complete the Taiwan root inventory."""
import math
from tw_forms import variants
from pathlib import Path
words = {}
roots = {}
for line in Path("pack/cjtw.dict.yaml").open():
    fields = line.rstrip().split("\t")
    if len(fields) != 3 or not fields[2].isdigit():
        continue
    word, code, count = fields
    if not 1 <= len(word) <= 5 or len(word.encode()) != 3 * len(word):
        continue
    if len(word) == 1:
        roots.setdefault(word, code)
    if int(count) >= 160 or len(word) == 1:
        for spelling in variants(word):
            words[spelling] = max(int(count), words.get(spelling, 0))
with open("pack/cjtw.seg", "w") as out:
    for word, freq in words.items():
        cost = round(100 * (17 - math.log(max(1, freq)))) - 65 * (len(word)-1)
        print(word, cost, roots.get(word, "-"), file=out)

# Read-only open-addressed word table. Verify every hit against the full
# UTF-8 key. Also sort the language model once instead of at keyboard startup.
import struct
from collections import defaultdict
capacity = 1 << (len(words)*3//2).bit_length()
table = bytearray(18*capacity)
with open("pack/cjtw.roots","w") as out:
    for ch,code in roots.items():
        print(ch,code,file=out)
for line in Path("pack/cjtw.seg").open():
    word,cost,_ = line.split()
    data = word.encode()
    h = 2166136261
    for b in data:
        h = (h ^ b)*16777619 & 0xffffffff
    slot = h % capacity
    while table[18*slot]:
        slot = (slot+1)%capacity
    struct.pack_into("<B15sh",table,18*slot,len(data),data,int(cost))
Path('pack/cjtw.cost').write_bytes(table)
rows = defaultdict(list)
neighbors = defaultdict(list)
allowed = set(map(ord,roots))
for a,b,c,w in struct.iter_unpack('<4H',Path("pack/cjtw.lm").read_bytes()):
    if a not in allowed or b not in allowed or c and c not in allowed:
        continue
    rows[a].append((b<<32)|(c<<16)|w)
    if not c and w>=320:
        neighbors[0,a].append((w,b))
        neighbors[1,b].append((w,a))
with open('pack/cjtw.grams','wb') as out:
    for a,row in sorted(rows.items()):
        out.write(struct.pack('<II',a,len(row)))
        out.write(struct.pack('<%dQ'%len(row),*sorted(row)))
    out.write(bytes(8))
    for (direction,a),row in sorted(neighbors.items()):
        for w,b in sorted(row,reverse=True)[:48]:
            out.write(struct.pack('<4H',direction,a,w,b))
