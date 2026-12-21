"""Fit a candidate softmax using native decoder traces in build/mainland."""

import numpy as np, sys, runpy, subprocess, concurrent.futures
from pathlib import Path
from collections import defaultdict
from scipy.optimize import minimize

if "--collect" in sys.argv:
    sys.argv = ["dialogue", "1400:1800"]
    data = runpy.run_path("../../tests/dialogue.py")["cases"]
    sys.argv = ["noise", "3200:900"]
    data += runpy.run_path("../../tests/noise.py")["cases"]
    Path("trainkeys").write_text("".join(k + " " + s + "\n" for s, k in data))

    def job(i):
        with open("examples" + str(i), "w") as f:
            subprocess.run(
                ["./collect"],
                input="".join(k + "\n" for s, k in data[i::6]),
                text=True,
                stdout=subprocess.DEVNULL,
                stderr=f,
                check=True,
            )

    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        list(pool.map(job, range(6)))
labels = dict(map(str.split, open("trainkeys")))
groups = defaultdict(dict)
for i in range(6):
    for line in open("examples" + str(i)):
        key, w, *values = line.split()
        groups[key][w] = list(map(float, values))
rows = []
starts = []
for k, g in groups.items():
    if labels[k] in g and len(g) > 1:
        starts.append(len(rows))
        best = np.array(g[labels[k]])
        rows.extend(np.array(list(g.values())) - best)
x = np.array(rows)
index = np.repeat(np.arange(len(starts)), np.diff(starts + [len(rows)]))


def loss(w):
    y = x @ w
    top = np.maximum.reduceat(y, starts)
    z = np.exp(y - top[index])
    sums = np.add.reduceat(z, starts)
    return (np.log(sums) + top).sum() + 2 * w @ w, (z / sums[index]) @ x + 4 * w


result = minimize(loss, np.zeros(x.shape[1]), jac=True, method="L-BFGS-B")
assert result.success
print(len(starts), len(x), result.x)
Path("../../engine/native/rank_weights.h").write_text(
    "// Generated with scripts/rank.py\nstatic constexpr array<double,40> coefficients={"
    + ",".join(f"{w:.7f}" for w in result.x)
    + "};\n"
)
