"""Fit the portable sentence scorer in build/mainland.

Compile scripts/sentence_rows.cpp as collectrows in a directory containing
pack/cjtw.bin and pack/cjtw.window. Use --collect PATH to refresh training rows.
The input groups mirror scripts/rank.py and scripts/fit_gap.py.
"""

from pathlib import Path
from itertools import groupby
import argparse
import random
import subprocess
import sys
import numpy as np
from scipy.optimize import minimize

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tests"))
from continuous import examples  # noqa: E402

parser = argparse.ArgumentParser()
parser.add_argument("--collect", type=Path)
parser.add_argument(
    "--contrast",
    type=Path,
    help="Also train and write the MLX residual weights to this header",
)
parser.add_argument("--rows", type=Path, default=Path("sentence_rows.tsv"))
parser.add_argument(
    "--output", type=Path, default=root / "engine/native/sentence_weights.h"
)
args = parser.parse_args()

cases = []
for source, spec in (
    ("dialogue", "1400:1800"),
    ("noise", "3200:900"),
    ("dialogue", "400:1500:4:6"),
    ("noise", "1900:900:4:6"),
):
    cases.extend(examples(source, spec))
train = {w for w, k in cases}
held = {
    w
    for spec in ("4300:1900", "0:400:4:6", "0:400:14:20")
    for w, k in examples("dialogue", spec)
}
assert len(train) == 5100 and not train.intersection(held)
if args.collect:
    exe = args.collect.resolve()
    with args.rows.open("w") as output:
        for shard in range(6):
            payload = "".join(w + " " + k + "\n" for w, k in cases[shard::6])
            subprocess.run(
                [exe],
                cwd=exe.parent,
                stdout=output,
                text=True,
                input=payload,
                check=True,
            )

allowed = set(cases)
groups = []
with args.rows.open() as source:
    for (w, k), lines in groupby(map(str.split, source), key=lambda r: (r[0], r[1])):
        assert (w, k) in allowed
        rows = []
        for line in lines:
            if line[2] == "0" and rows:
                if len(rows) > 1:
                    groups.append((w, rows))
                rows = []
            assert int(line[2]) == len(rows) and len(line) == 60
            rows.append(line)
        if len(rows) > 1:
            groups.append((w, rows))
validation = set(random.Random(901).sample(sorted({w for w, _ in groups}), 900))
data = []
for word, rows in groups:
    choices = [r[3] for r in rows]
    if word not in choices or word in validation:
        continue
    matrix = np.array([r[4:] for r in rows], dtype=float)
    data.append(matrix - matrix[choices.index(word)])
x = np.concatenate(data)
sizes = np.array([len(a) for a in data])
start = sizes.cumsum() - sizes
index = np.repeat(np.arange(len(data)), sizes)


def loss(weights):
    scores = x @ weights
    peak = np.maximum.reduceat(scores, start)
    z = np.exp(scores - peak[index])
    norm = np.add.reduceat(z, start)
    return (peak + np.log(norm)).sum() + 2 * weights @ weights, (
        z / norm[index]
    ) @ x + 4 * weights


fit = minimize(
    loss, np.zeros(56), jac=True, method="L-BFGS-B", options={"maxiter": 400}
)
assert fit.success, fit.message
wins = losses = 0
for word, rows in groups:
    if word not in validation:
        continue
    scores = np.array([r[4:] for r in rows], dtype=float) @ fit.x
    i = scores.argmax()
    if scores[i] > scores[0] + 1:
        wins += rows[i][3] == word
        losses += rows[0][3] == word
print("Validation gains and losses", wins, losses)
args.output.write_text(
    "static constexpr array<double,56> sentenceWeights={"
    + ",".join(f"{v:.10g}" for v in fit.x)
    + "};\n"
)


def fit_contrast(rows, held, coef_values, header):
    """Fit a residual to the linear scorer, splitting at the sentence level."""
    import mlx.core as mx
    import mlx.nn as nn
    import mlx.optimizers as optim

    mx.random.seed(773)
    rng = np.random.default_rng(773)

    def tensors(rows):
        X = []
        Y = []
        M = []
        for w, group in rows:
            p = [line[3] for line in group]
            x = np.array([line[4:] for line in group], float)
            if w not in p:
                continue
            X.append(np.pad(x, ((0, 5 - len(p)), (0, 0))))
            M.append([0.0] * len(p) + [-1e5] * (5 - len(p)))
            Y.append(p.index(w))
        return (
            np.array(X, dtype="f"),
            np.array(M, dtype="f"),
            np.array(Y, dtype=np.int32),
        )

    X, M, Y = tensors([r for r in rows if r[0] not in held])
    V, N, W = tensors([r for r in rows if r[0] in held])
    coef = mx.array(coef_values.astype("f"))

    def encode(x):
        return np.concatenate([x - x[:, :1], np.repeat(x[:, :1], 5, axis=1)], axis=2)

    mean = encode(X)[M == 0].mean(0)
    std = encode(X)[M == 0].std(0).clip(0.3, None)

    class Net(nn.Module):
        def __init__(self):
            super().__init__()
            self.fc = nn.Linear(112, 32)
            self.out = nn.Linear(32, 1, bias=False)

        def __call__(self, x):
            a = mx.concatenate(
                [x - x[:, :1], mx.broadcast_to(x[:, :1], x.shape)], axis=-1
            )
            a = mx.clip((a - mx.array(mean)) / mx.array(std), -5, 5)
            return x @ coef + self.out(nn.relu(self.fc(a))).squeeze(-1)

    net = Net()
    opt = optim.AdamW(0.003, weight_decay=0.05)

    def objective(model, x, m, y):
        return nn.losses.cross_entropy(model(x) + m, y, reduction="mean")

    grad = nn.value_and_grad(net, objective)
    best = 10.0
    for epoch in range(30):
        for batch in np.array_split(rng.permutation(len(X)), 65):
            loss, g = grad(
                net, mx.array(X[batch]), mx.array(M[batch]), mx.array(Y[batch])
            )
            opt.update(net, g)
            mx.eval(net.parameters(), opt.state)
        z = net(mx.array(V)) + mx.array(N)
        ll = float(nn.losses.cross_entropy(z, mx.array(W), reduction="mean").item())
        print(epoch, ll, (np.array(z).argmax(1) == W).sum(), flush=True)
        if ll < best:
            best = ll
            stale = 0
            result = dict(
                mean=mean,
                std=std,
                a=np.array(net.fc.weight),
                b=np.array(net.fc.bias),
                o=np.array(net.out.weight),
            )
        else:
            stale += 1
            if stale >= 4:
                break
    with open(header, "w") as out:
        for name, a in result.items():
            print(
                f"static constexpr array<float,{a.size}> contrast_{name}={{", file=out
            )
            for j, x in enumerate(a.ravel()):
                print(f"{x:.9e}f,", end="\n" if j % 6 == 5 else "", file=out)
            print("};", file=out)


if args.contrast:
    fit_contrast(groups, validation, fit.x, args.contrast)
