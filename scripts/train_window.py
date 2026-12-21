"""Train the optional portable masked-character model on the dialogue snapshot.

Run from build/mainland with PYTHONPATH=lib. The bundled weights are consumed
directly by the portable decoder, so building the app does not require MLX.
Run fit_gap.py --window afterwards to calibrate the contextual scorer.
"""

import re
import bz2
import zlib
import hashlib
from collections import Counter
import opencc
import numpy as np
import mlx.core as mx
import mlx.nn as nn
import mlx.optimizers as optim
from pathlib import Path

mx.random.seed(812)
rng = np.random.default_rng(812)
codes = dict(reversed([line.split() for line in open("pack/cjtw.roots")]))
digest = hashlib.sha256(Path("detailed.bz2").read_bytes()).hexdigest()
notice = Path("../../engine/pack/Tatoeba-NOTICE.txt").read_text()
if "SHA256 " + digest not in notice:
    raise ValueError("The dialogue data must match the attributed training snapshot")
cc = opencc.OpenCC("s2tw")
seen = set()
with bz2.open("detailed.bz2", "rt") as source:
    for line in source:
        raw = line.split(chr(9))[2]
        for phrase in re.findall("[一-鿿]{3,}", cc.convert(raw)):
            if zlib.crc32(phrase.encode()) % 10:
                seen.add(phrase)
sentences = sorted(seen)
assert not seen.intersection(Path("heldout.txt").read_text().split())
# Reserve token 0 for unknown characters, 1 and 2 for left and right padding.
rng.shuffle(sentences)
freq = Counter("".join(sentences[2000:]))
vocab = ["", "", ""] + [c for c, n in freq.most_common() if n >= 5 and c in codes][
    :3500
]
ids = {c: i for i, c in enumerate(vocab)}
width = np.array([len(codes.get(c, "")) for c in vocab], dtype=np.int32)


def examples(phrases):
    rows = []
    for s in phrases:
        v = [1] * 4 + [ids.get(c, 0) for c in s] + [2] * 4
        for i in range(5, len(v) - 5):
            if v[i] >= 3:
                rows.append(v[i - 4 : i] + v[i + 1 : i + 5] + [v[i]])
    return np.array(rows, np.int32)


train = examples(sentences[2000:])
dev = examples(sentences[:2000])
print("vocab/positions", len(vocab), len(train), len(dev), flush=True)


class Model(nn.Module):
    def __init__(self):
        super().__init__()
        self.embed = nn.Embedding(len(vocab), 48)
        self.proj = nn.Linear(384, 128)
        self.out = nn.Linear(128, len(vocab))

    def __call__(self, x):
        return self.out(nn.relu(self.proj(self.embed(x).reshape((-1, 384)))))


model = Model()
optimizer = optim.AdamW(learning_rate=0.003, weight_decay=0.01)
sizes = mx.array(width)


def logits(model, b):
    y = b[:, -1]
    z = model(b[:, :-1])
    return mx.where(sizes[None, :] == sizes[y, None], z, -1e6)


def loss(model, b):
    z = logits(model, b)
    return nn.losses.cross_entropy(z, b[:, -1], reduction="mean")


grad = nn.value_and_grad(model, loss)


def step(batch):
    val, g = grad(model, batch)
    optimizer.update(model, g)
    mx.eval(model.parameters(), optimizer.state, val)


def evaluate():
    score = 0.0
    for i in range(0, len(dev), 1024):
        b = mx.array(dev[i : i + 1024])
        z = logits(model, b)
        score += int(mx.sum(mx.argmax(z, axis=1) == b[:, -1]).item())
    return score / len(dev)


def save():
    with open("cjtw.window.tmp", "wb") as f:
        f.write(b"CJWIN001")
        np.array([len(vocab)], "<u4").tofile(f)
        np.array([ord(c) if c else 0 for c in vocab], "<u2").tofile(f)
        for a in (
            model.embed.weight,
            model.proj.weight,
            model.proj.bias,
            model.out.weight,
            model.out.bias,
        ):
            np.asarray(a, dtype="<f4").tofile(f)


best = 0
for epoch in range(10):
    rng.shuffle(train)
    if epoch == 6:
        optimizer.learning_rate = 0.001
    for i in range(0, len(train) - 1023, 1024):
        step(mx.array(train[i : i + 1024]))
    acc = evaluate()
    print(epoch, acc, flush=True)
    if acc > best:
        best = acc
        save()
    elif epoch >= 4:
        break

Path("cjtw.window.tmp").replace("../../engine/pack/cjtw.window")
