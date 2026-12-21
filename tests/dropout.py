"""Stress adjacent key loss separately from the 13,500-case score.

Use the reserved development sentences, never the ranking training set.
Run in build/mainland with one or more local decoder executables.
"""
from pathlib import Path
import random
import runpy
import subprocess
import sys

executables = sys.argv[1:]
sys.argv = ["dialogue", "0:0"]
source = runpy.run_path(str(Path(__file__).with_name("dialogue.py")))
codes = source["codes"]
rng = random.Random(521)
cases = []
for word in sorted(source["dev"]):
    roots = [codes[c] for c in word]
    key = "".join(roots)
    # Removing an entire two-root character is a different ambiguity.
    starts, boundaries = [], []
    offset = 0
    for root in roots:
        if len(root) >= 3:
            starts.extend(range(offset, offset + len(root) - 1))
        offset += len(root)
        if offset < len(key):
            boundaries.append(offset - 1)
    if not starts:
        continue
    i, j = rng.choice(starts), rng.choice(boundaries)
    for label, typed in (
        ("clean", key),
        ("single", key[:i] + key[i+1:]),
        ("within", key[:i] + key[i+2:]),
        ("boundary", key[:j] + key[j+2:]),
    ):
        cases.append((label, word, typed))

for exe in executables:
    output = subprocess.check_output(
        [exe], input="".join(k+"\n" for _, _, k in cases), text=True
    )
    scores = {}
    for (label, word, key), row in zip(cases, output.splitlines(), strict=True):
        prefix, _, candidates = row.partition(" ")
        assert prefix == key
        words = [t.split()[0] for t in candidates.split("|") if t]
        counts = scores.setdefault(label, [0, 0, 0, 0])
        counts[3] += 1
        for n, cutoff in enumerate((1, 5, 15)):
            counts[n] += word in words[:cutoff]
    print(exe, scores, flush=True)
