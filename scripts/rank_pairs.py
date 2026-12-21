"""Choose competing hypotheses from the traces produced by rank.py --collect.
Run in build/mainland, then run masked_scores.py and fit_semantic.py.
"""

import collections, json, numpy as np
from pathlib import Path

g = collections.defaultdict(dict)
labels = dict(map(str.split, open("trainkeys")))
for i in range(6):
    for row in open("examples" + str(i)):
        k, w, *v = row.split()
        g[k][w] = list(map(float, v))
coef = np.array(
    list(
        map(
            float,
            Path("../../engine/native/rank_weights.h")
            .read_text()
            .split("{")[1]
            .split("}")[0]
            .split(","),
        )
    )
)


def score(x):
    fit = sum(a * b for a, b in zip(x[19:24], [480, 290, 850, 1200, 475]))
    return (x[0] * 500 + x[13] * 400 + fit) / 4 + 240 * (x @ coef)


with open("training.jsonl", "w") as f, open("training-features.jsonl", "w") as ft:
    for k, group in g.items():
        best = sorted(group, key=lambda w: -score(group[w]))[:5]
        if labels[k] not in best or len(best) < 2:
            continue
        print(
            json.dumps(
                [
                    labels[k],
                    k,
                    [(w, int(score(group[w])), int(group[w][1])) for w in best],
                ],
                ensure_ascii=False,
            ),
            file=f,
        )
        print(json.dumps([group[w] for w in best]), file=ft)
