"""Paired comparison. Resample sentences, keeping their five variants together."""
import json
import random
import sys
from collections import defaultdict
from pathlib import Path


def compare(before, after):
    clusters = defaultdict(list)
    wins = losses = 0
    with Path(before).open() as old, Path(after).open() as new:
        for a, b in zip(old, new, strict=True):
            word, key, first = json.loads(a)
            target, typed, second = json.loads(b)
            assert (word, key) == (target, typed)
            left = bool(first and first[0][0] == word)
            right = bool(second and second[0][0] == word)
            wins += right and not left
            losses += left and not right
            clusters[word].append((int(right), int(right) - int(left)))
    assert clusters and all(len(rows) == 5 for rows in clusters.values())
    rng = random.Random(1463)
    for col, label in enumerate(("top1", "delta")):
        scores = [sum(x[col] for x in rows) for rows in clusters.values()]
        n = len(scores)
        distribution = sorted(
            sum(rng.choices(scores, k=n)) * 20 / n for _ in range(3000)
        )
        print(label, round(sum(scores)*20/n, 2), "95% interval",
              round(distribution[75], 2), round(distribution[-76], 2))
    print("gained", wins, "lost", losses, "sentences", len(clusters))


if __name__ == "__main__":
    compare(*sys.argv[1:])
