"""Train a local softmax ranker; split by complete sentence, never individual masks."""

import numpy as np
from scipy.optimize import minimize
from itertools import groupby
from pathlib import Path
import random
import sys
import subprocess

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))
from continuous import examples

# The four evaluation partitions are held out as whole sentences.
if "--collect" in sys.argv:
    train = {
        s
        for group in ("1400:1800", "3200:900", "400:1500:4:6", "1900:900:4:6")
        for s, _ in examples("dialogue", group)
    }
    tests = {
        s
        for group in ("4300:1000", "5300:900", "0:400:4:6", "0:400:14:20")
        for s, _ in examples("dialogue", group)
    }
    assert len(train) == 5100 and len(tests) == 2700 and not train.intersection(tests)
    source = "".join(w + "\n" for w in sorted(train, key=lambda w: (len(w), w)))
    Path("gap_train_words").write_text(source)
    with open("gaptrain.tsv", "w") as out:
        subprocess.run(
            ["./gapcollector"], input=source, text=True, stdout=out, check=True
        )

held = set(
    random.Random(7412).sample(
        sorted(set(open("gap_train_words").read().split())), 1020
    )
)


def window_scores():
    """Keep the same competing characters but replace BERT scores with local logits."""
    from itertools import islice

    with open("../../engine/pack/cjtw.window", "rb") as f:
        assert f.read(8) == b"CJWIN001"

        n = int(np.fromfile(f, "<u4", 1)[0])
        ids = {chr(int(c)): i for i, c in enumerate(np.fromfile(f, "<u2", n))}

        def load(a, b):
            return np.fromfile(f, "<f4", a * b).reshape(a, b)

        emb = load(n, 48)
        proj = load(128, 384)
        bias = load(1, 128)
        out = load(n, 128)
        ob = load(1, n)
    with open("gaptrain.tsv") as f, open("windowtrain.tsv", "w") as w:
        data = (
            (key, list(g))
            for key, g in groupby(
                map(str.split, f), key=lambda row: (row[0], int(row[1]) // 3)
            )
        )
        while batch := list(islice(data, 512)):
            inputs = []
            for (word, i), group in batch:
                seq = [1] * 4 + [ids.get(c, 0) for c in word] + [2] * 4
                inputs.append(seq[i : i + 4] + seq[i + 5 : i + 9])
            z = (
                np.maximum(
                    emb[np.array(inputs)].reshape(len(batch), 384) @ proj.T + bias, 0
                )
                @ out.T
                + ob
            )
            for j, ((word, i), group) in enumerate(batch):
                for row in group:
                    token = ids.get(row[2])
                    row[4] = str(round(float(z[j, token]), 5)) if token else "-7"
                    print(" ".join(row), file=w)


portable = "--window" in sys.argv
if portable:
    window_scores()
groups = [[], []]
with open("windowtrain.tsv" if portable else "gaptrain.tsv") as f:
    for (phrase, index), collection in groupby(
        map(str.split, f), key=lambda row: (row[0], row[1])
    ):
        rows = list(collection)
        target = next((i for i, r in enumerate(rows) if r[3] == "1"), -1)
        if target < 0:
            continue
        x = np.asarray([r[4:] for r in rows], dtype=float)
        groups[int(phrase in held)].append((x, target))


def dataset(groups):
    x = np.concatenate([a - a[t] for a, t in groups])
    sizes = np.array([len(a) for a, t in groups])
    offsets = sizes.cumsum() - sizes
    idx = np.repeat(np.arange(len(groups)), sizes)
    return x, offsets, idx


x, start, idx = dataset(groups[0])


def loss(w):
    y = x @ w
    peak = np.maximum.reduceat(y, start)
    p = np.exp(y - peak[idx])
    norm = np.add.reduceat(p, start)
    return np.sum(peak + np.log(norm)) + 2 * w @ w, (p / norm[idx]) @ x + 4 * w


r = minimize(
    loss, np.zeros(x.shape[1]), jac=True, method="L-BFGS-B", options={"maxiter": 200}
)
assert r.success, r.message
print("fit and validation sizes", *[len(g) for g in groups])
for g in groups:
    print(
        "model only vs contextual",
        sum(np.argmax(a[:, 0]) == t for a, t in g),
        sum(np.argmax(a @ r.x) == t for a, t in g),
    )
print(r.x)
name, header = (
    ("phoneWeights", "phone_weights.h")
    if portable
    else ("localWeights", "context_weights.h")
)
(Path("../../engine/native") / header).write_text(
    "static constexpr array<double,18> "
    + name
    + "={"
    + ",".join(f"{v:.8g}" for v in r.x)
    + "};\n"
)
