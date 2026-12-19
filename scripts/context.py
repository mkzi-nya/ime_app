"""Index phrases by the exact Cangjie roots on either side of one damaged character."""

import math
import struct
from pathlib import Path

rows = []
roots = {}
phrases = {}
for line in Path("pack/cjtw.dict.yaml").open():
    parts = line.rstrip().split("\t")
    if len(parts) != 3:
        continue
    word, codes, count = parts
    keys = codes.split()
    if len(word) == 1:
        roots.setdefault(word, codes)
    elif 3 <= len(word) <= 7 and len(keys) == len(word) and int(count) >= 40:
        phrases[word] = (int(count), keys)

# Wanxiang contains common conversational phrases absent from the base table.
for line in Path("wan.dict").open():
    parts = line.rstrip().split("\t")
    if len(parts) != 3 or not parts[2].isdigit():
        continue
    word, _, n = parts
    n = int(n)
    if not 3 <= len(word) <= 7 or n < 1200 or not all(c in roots for c in word):
        continue
    if word not in phrases:
        phrases[word] = (min(1800, n // 5), [roots[c] for c in word])

# Preserve the user's written variant when it is part of the exact context.
for word, (count, keys) in list(phrases.items()):
    for src, dst in (("你", "妳"), ("臺", "台"), ("裡", "裏")):
        if src in word and count >= 250:
            variant = word.replace(src, dst)
            phrases.setdefault(
                variant,
                (count, [roots[c] if c == dst else k for c, k in zip(variant, keys)]),
            )

for word, (count, keys) in phrases.items():
    score = round(100 * (math.log(int(count)) - 16.25))
    for pos in range(len(keys)):
        if pos in (0, len(keys) - 1) and (count < 1200 or len(keys[pos]) < 2):
            continue
        left, right = "".join(keys[:pos]), "".join(keys[pos + 1 :])
        if len(left) + len(right) < 4 or max(len(left), len(right)) > 12:
            continue
        h = 2166136261
        for c in (right[::-1] + "." + left[::-1]).encode():
            h = ((h ^ c) * 16777619) & 0xFFFFFFFF
        rows.append((h, score, word, keys[pos], left, right))

capacity = 1 << (int(len(rows) * 1.5)).bit_length()
slots = [0] * capacity
data = bytearray(b"\0")
for h, score, word, missing, left, right in rows:
    slot = h & (capacity - 1)
    while slots[slot]:
        slot = (slot + 1) & (capacity - 1)
    slots[slot] = len(data)
    data.extend(struct.pack("<IhBBB", h, score, len(left), len(right), len(missing)))
    data.extend((left + right + missing + word + "\0").encode())
with open("pack/cjtw.ctx", "wb") as f:
    f.write(struct.pack("<I", capacity))
    f.write(struct.pack("<%dI" % capacity, *slots))
    f.write(data)
print(len(rows), "context entries")
