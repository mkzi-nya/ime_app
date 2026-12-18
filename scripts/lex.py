from collections import defaultdict
from itertools import product, islice
from math import log
from pathlib import Path
import sys

codes = defaultdict(list)
freq = {}
for line in open("pack/cjtw.dict.yaml"):
    t = line.rstrip().split("\t")
    if len(t) != 3:
        continue
    w, k, n = t
    if len(w) == 1:
        codes[w].append(k)
    freq[w] = int(n)
base = len(freq)
if Path("wan.dict").exists():
    for line in open("wan.dict"):
        t = line.rstrip().split("\t")
        if len(t) != 3 or not t[2].isdigit():
            continue
        w, _, n = t
        n = int(n)
        if not 2 <= len(w) <= 9 or n < 175 or not all(c in codes for c in w):
            continue
        # Wanxiang uses a compressed frequency scale. Keep local frequencies dominant.
        val = min(30000, int(25 * 2 ** (min(n, 1800) / 160)))
        freq[w] = max(freq.get(w, 0), val)
print(base, len(freq), file=sys.stderr)
for w, n in freq.items():
    if len(w) == 1:
        if n < 3:
            continue
        opts = codes[w]
    else:
        if n < 14:
            continue
        opts = dict.fromkeys(
            "".join(x)
            for x in islice(
                product(
                    *[
                        [k for k in codes[c] if not k.startswith("x")] or codes[c]
                        for c in w
                    ]
                ),
                6 if n >= 1000 else 1,
            )
        )
    for k in opts:
        score = log(max(n, 1)) - 17 + (0.75 if len(w) > 1 else 0)
        print(k, w, round(100 * score))
