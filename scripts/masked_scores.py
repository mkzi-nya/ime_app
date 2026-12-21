"""Compute log probabilities at changed characters and their immediate neighbors."""

import mlx.core as m, mlx.nn as nn, opencc, numpy as np
import json

vocab = open("tiny.vocab.txt").read().rstrip("\n").split("\n")
ids = {c: i for i, c in enumerate(vocab)}
cc = opencc.OpenCC("t2s")


def encode(text):
    return [101] + [ids.get(c, 100) for c in cc.convert(text + "。")] + [102]


parameters = {
    k.replace(".gamma", ".weight").replace(".beta", ".bias"): v.astype(m.float16)
    for k, v in m.load("bert.model.safetensors").items()
}
emb = parameters["bert.embeddings.word_embeddings.weight"]


def norm(x, p):
    return m.fast.layer_norm(
        x, parameters[p + ".weight"], parameters[p + ".bias"], 1e-6
    )


def linear(x, p):
    return x @ parameters[p + ".weight"].T + parameters[p + ".bias"]


def forward(x, at):
    b, t = x.shape
    z = norm(
        emb[x]
        + parameters["bert.embeddings.position_embeddings.weight"][:t]
        + parameters["bert.embeddings.token_type_embeddings.weight"][0],
        "bert.embeddings.LayerNorm",
    )
    for i in range(12):
        p = f"bert.encoder.layer.{i}."
        q, k, v = [
            linear(z, p + "attention.self." + a)
            .reshape(b, t, 12, 64)
            .transpose(0, 2, 1, 3)
            for a in ("query", "key", "value")
        ]
        y = (
            m.fast.scaled_dot_product_attention(
                q,
                k,
                v,
                scale=0.125,
                mask=m.where(x[:, None, None, :] == 0, -1e4, 0.0).astype(z.dtype),
            )
            .transpose(0, 2, 1, 3)
            .reshape(b, t, 768)
        )
        z = norm(
            z + linear(y, p + "attention.output.dense"),
            p + "attention.output.LayerNorm",
        )
        z = norm(
            z
            + linear(nn.gelu(linear(z, p + "intermediate.dense")), p + "output.dense"),
            p + "output.LayerNorm",
        )
    z = z[m.arange(b), at]
    z = norm(
        nn.gelu(linear(z, "cls.predictions.transform.dense")),
        "cls.predictions.transform.LayerNorm",
    )
    return (z @ emb.T + parameters["cls.predictions.bias"]).astype(m.float32)


data = list(map(json.loads, open("training.jsonl")))
queries = {}
pairs = []


def mask(row, j):
    key = tuple(row[:j] + [103] + row[j + 1 :])
    if key not in queries:
        queries[key] = len(queries)
    return queries[key], row[j]


for word, key, choices in data:
    x = encode(choices[0][0])
    items = []
    for t, score, errors in choices[1:]:
        y = encode(t)
        a = 1
        while a < min(len(x), len(y)) - 1 and x[a] == y[a]:
            a += 1
        b = 1
        while b < min(len(x), len(y)) - a and x[-1 - b] == y[-1 - b]:
            b += 1
        items.append(
            (
                [
                    mask(x, j)
                    for j in range(max(1, a - 1), min(len(x) - 1, len(x) - b + 1))
                ],
                [
                    mask(y, j)
                    for j in range(max(1, a - 1), min(len(y) - 1, len(y) - b + 1))
                ],
            )
        )
    pairs.append(items)
rows = list(queries)
y = np.zeros((len(rows), max(map(len, rows))), dtype=np.int32)
for i, row in enumerate(rows):
    y[i, : len(row)] = row
print(y.shape, flush=True)
allids = [set() for _ in rows]
for items in pairs:
    for a, b in items:
        for i, k in a + b:
            allids[i].add(k)
values = {}
for i in range(0, len(rows), 192):
    batch = y[i : i + 192]
    batch = batch[:, : int((batch != 0).sum(axis=1).max())]
    logits = forward(m.array(batch), m.array((batch == 103).argmax(1).astype(np.int32)))
    logp = logits - m.logsumexp(logits, axis=1, keepdims=True)
    keys = [(j, k) for j in range(i, i + len(batch)) for k in allids[j]]
    vals = logp[
        m.array([j - i for j, k in keys]), m.array([k for j, k in keys])
    ].tolist()
    values.update(zip(keys, vals))

json.dump(
    [
        [[[values[t] for t in a], [values[t] for t in b]] for a, b in items]
        for items in pairs
    ],
    open("trainpunct.json", "w"),
)
