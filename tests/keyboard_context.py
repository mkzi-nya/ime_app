"""Check realistic displaced typing separately from the general accuracy suite.

Run in build/mainland. Use only the reserved development sentences for each
length range. Do not include this stress set in the general accuracy score.
"""

from collections import Counter
from pathlib import Path
import random
import runpy
import subprocess
import sys

executables = sys.argv[1:]
rng = random.Random(88721)
rows = ("qwertyuiop", "asdfghjkl", "zxcvbnm")


def shifted(key, direction):
    row = next(row for row in rows if key in row)
    pos = row.index(key)
    neighbor = pos + direction
    if not 0 <= neighbor < len(row):
        neighbor = pos - direction
    return row[neighbor]


cases = []
for span in ("4:6", "7:13", "14:20"):
    sys.argv = ["dialogue", "0:0:" + span]
    source = runpy.run_path(str(Path(__file__).with_name("dialogue.py")))
    for phrase in sorted(source["dev"]):
        roots = [source["codes"][c] for c in phrase]
        positions = [i for i in range(1, len(roots) - 1) if len(roots[i]) >= 2]
        if not positions:
            continue
        i = rng.choice(positions)
        direction = rng.choice((-1, 1))
        damaged = roots.copy()
        damaged[i] = "".join(shifted(c, direction) for c in roots[i])
        cases.append((span, "displaced", phrase, "".join(damaged)))
        # A second error elsewhere breaks one of the exact flanks.
        others = [j for j in range(len(roots)) if abs(i - j) >= 2]
        if others:
            j = rng.choice(others)
            damaged[j] = shifted(roots[j][0], -direction) + roots[j][1:]
            cases.append((span, "plus slip", phrase, "".join(damaged)))

for exe in executables:
    data = "".join(key + "\n" for _, _, _, key in cases)
    lines = subprocess.check_output([exe], input=data, text=True).splitlines()
    scores = Counter()
    for (span, kind, phrase, key), line in zip(cases, lines, strict=True):
        prefix, _, tail = line.partition(" ")
        assert prefix == key
        words = [x.split()[0] for x in tail.split("|") if x.strip()]
        for length in (span, "all"):
            scores[length, kind, 0] += 1
            for limit in (1, 5, 15):
                scores[length, kind, limit] += phrase in words[:limit]
    for length, kind in sorted({k[:2] for k in scores}):
        print(
            exe,
            length,
            kind,
            "top1/5/15/total",
            [scores[length, kind, k] for k in (1, 5, 15, 0)],
            flush=True,
        )
