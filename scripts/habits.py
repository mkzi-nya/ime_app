"""Build character readings and frequent left/right neighbours. No user data."""

from collections import Counter, defaultdict
from unicodedata import normalize, combining
from pathlib import Path

sounds = defaultdict(Counter)
for line in Path("wan.dict").open():
    fields = line.rstrip().split("\t")
    if len(fields) != 3 or not fields[2].isdigit():
        continue
    w, p, n = fields
    parts = p.split()
    if len(w) == len(parts):
        for c, syllable in zip(w, parts):
            sounds[c][syllable] += min(10000, int(n))

codes = {}
pairs = Counter()
for line in Path("pack/cjtw.dict.yaml").open():
    row = line.rstrip().split("\t")
    if len(row) != 3:
        continue
    word, code, weight = row
    if len(word) == 1:
        codes.setdefault(word, code)
    elif len(word) <= 7 and int(weight) >= 80:
        for a, b in zip(word, word[1:]):
            pairs[a + b] += int(weight)
# Rank neighbours by frequency. Keep the tail to exclude legitimate rare pairs.
neighbours = defaultdict(list)
for pair, n in pairs.most_common():
    a, b = pair
    if len(a.encode()) != 3 or len(b.encode()) != 3:
        continue
    for key, value in ((">" + a, b), ("<" + b, a)):
        neighbours[key].append(value)
with Path("pack/cjtw.habits").open("w") as f:
    for c, k in codes.items():
        if c not in sounds:
            continue
        s = sounds[c].most_common(1)[0][0]
        sound = "".join(x for x in normalize("NFD", s) if not combining(x))
        print(c, k, sound, file=f)
    print("-", file=f)
    for k, v in sorted(neighbours.items()):
        print(k + "".join(v), file=f)
