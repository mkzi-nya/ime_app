"""Run from build with two CLI decoders. No hand-selected candidate ranking."""

import subprocess, sys, random

rng = random.Random(123)
rows = []
for line in open("pack/cjtw.dict.yaml"):
    t = line.rstrip().split("\t")
    if len(t) != 3:
        continue
    w, k, n = t
    keys = k.split()
    if len(w) == len(keys) and 3 <= len(w) <= 6 and int(n) >= 400:
        rows.append((w, keys))
cases = []
for w, keys in rng.sample(rows, 400):
    i = rng.randrange(1, len(keys) - 1)
    cases.append((w, "".join(keys), 0))
    for j in (1, 2):
        alt = "".join(
            rng.choice("abcdefghijklmnopqrstuvwxyz".replace(c, "")) for c in keys[i]
        )
        if j == 2:
            alt = alt[:-1] if len(alt) > 2 else alt + "q"
        cases.append((w, "".join(keys[:i]) + alt + "".join(keys[i + 1 :]), j))


def run(exe):
    lines = subprocess.check_output(
        [exe], input="".join(k + "\n" for w, k, j in cases), text=True
    ).splitlines()
    assert len(lines) == len(cases)
    ranks = []
    for (w, k, j), line in zip(cases, lines):
        res = [x.split()[0] for x in line[len(k) + 1 :].split("|") if x]
        ranks.append(res.index(w) + 1 if w in res else 999)
    for j in range(3):
        print(exe, j, [sum(r <= limit for r in ranks[j::3]) for limit in (1, 5, 15)])
    return ranks


a, b = map(run, sys.argv[1:])
for j in range(3):
    print("lost first", j, sum(x == 1 and y != 1 for x, y in zip(a[j::3], b[j::3])))
