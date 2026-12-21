"""Recover fully mistyped interior roots using both flanks.

Run in build/mainland. Only the 200 reserved development sentences are
used here. Scores are separate from the four continuous.py partitions.
"""

import random
import runpy
import subprocess
import sys
from pathlib import Path

executables = sys.argv[1:]
sys.argv = ["dialogue", "0:0"]
source = runpy.run_path(str(Path(__file__).with_name("dialogue.py")))
rng = random.Random(971)
cases = []
for phrase in sorted(source["dev"]):
    roots = [source["codes"][c] for c in phrase]
    for i in range(1, len(roots) - 1):
        if len(roots[i]) < 2:
            continue
        damaged = roots.copy()
        damaged[i] = "".join(
            rng.choice("abcdefghijklmnopqrstuvwxyz".replace(c, "")) for c in roots[i]
        )
        cases.append((phrase, "".join(damaged), i))

for exe in executables:
    rows = subprocess.check_output(
        [exe], input="".join(k + "\n" for _, k, _ in cases), text=True
    ).splitlines()
    hits = [0, 0, 0]
    flanks = 0
    for (phrase, key, i), line in zip(cases, rows, strict=True):
        prefix, _, result = line.partition(" ")
        assert prefix == key
        words = [x.split()[0] for x in result.split("|") if x]
        flanks += any(
            len(x) >= len(phrase)
            and x.startswith(phrase[:i])
            and x.endswith(phrase[i + 1 :])
            for x in words
        )
        for j, limit in enumerate((1, 5, 15)):
            hits[j] += phrase in words[:limit]
    print(exe, "top1/5/15", hits, "both flanks", flanks, "total", len(cases))
