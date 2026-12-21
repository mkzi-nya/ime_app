"""Synthetic touch errors on separate conversational phrases. Run in build/mainland."""

from collections import Counter
from pathlib import Path
from random import Random
import argparse
import runpy
import subprocess
import sys


def variants(roots, rng):
    rows = ("qwertyuiop", "asdfghjkl", "zxcvbnm")
    positions = {
        letter: (col + inset, row)
        for row, (letters, inset) in enumerate(zip(rows, (0, 0.5, 1.5)))
        for col, letter in enumerate(letters)
    }

    def near(letter):
        left, top = positions[letter]
        return rng.choice(
            [
                key
                for key, (horizontal, vertical) in positions.items()
                if key != letter
                and (horizontal - left) ** 2 + (vertical - top) ** 2 <= 1.26
            ]
        )

    def drift(text):
        direction = rng.choice((-1, 1))
        result = []
        for key in text:
            row = rows[positions[key][1]]
            index = row.index(key) + direction
            result.append(row[index] if 0 <= index < len(row) else near(key))
        return "".join(result)

    keys = "".join(roots)
    boundary = sum(map(len, roots[: rng.randrange(1, len(roots))]))
    center = rng.randrange(1, len(roots) - 1)
    yield "clean", keys
    yield "first", drift(roots[0]) + "".join(roots[1:])
    yield "last", "".join(roots[:-1]) + drift(roots[-1])
    yield (
        "interior",
        "".join(roots[:center]) + drift(roots[center]) + "".join(roots[center + 1 :]),
    )
    yield (
        "cross",
        keys[: boundary - 1]
        + drift(keys[boundary - 1 : boundary + 1])
        + keys[boundary + 1 :],
    )
    yield "first_missing", keys[1:]
    yield "last_missing", keys[:-1]
    yield "boundary_missing", keys[: boundary - 1] + keys[boundary + 1 :]
    first, second = sorted(rng.sample(range(len(keys)), 2))
    yield (
        "two_neighbors",
        keys[:first]
        + near(keys[first])
        + keys[first + 1 : second]
        + near(keys[second])
        + keys[second + 1 :],
    )
    yield (
        "mixed",
        keys[:first]
        + keys[first + 1 : second]
        + near(keys[second])
        + keys[second + 1 :],
    )


def suite():
    words = Path(__file__).with_name("mobile_phrases.txt").read_text().split()
    assert len(words) == len(set(words)) == 60
    for filename in (
        "heldout.txt",
        "windowtrain.txt",
        "targets",
        "trainkeys",
        "shorttrainkeys",
    ):
        if Path(filename).exists():
            assert not set(words).intersection(Path(filename).read_text().split()), (
                filename
            )
    codes = {}
    for line in Path("pack/cjtw.roots").read_text().splitlines():
        word, root = line.split()
        codes.setdefault(word, root)
    rng = Random(328144)
    cases = []
    for word in words:
        roots = [codes[char] for char in word]
        for label, keys in variants(roots, rng):
            assert 0 < len(keys) <= 100 and (keys == "".join(roots)) == (
                label == "clean"
            )
            cases.append((word, label, keys))
    assert len(cases) == 600
    return cases


def boundary_suite():
    cases = []
    rng = Random(412700)
    previous = sys.argv
    try:
        for lengths in ("4:6", "7:13", "14:20"):
            sys.argv = ["dialogue", "0:0:" + lengths]
            source = runpy.run_path(str(Path(__file__).with_name("dialogue.py")))
            for word in sorted(source["dev"]):
                roots = [source["codes"][letter] for letter in word]
                for label, keys in variants(roots, rng):
                    if label in {"first", "last", "first_missing", "last_missing"}:
                        cases.append((word, label, keys))
    finally:
        sys.argv = previous
    assert len(cases) == 2400
    return cases


def report(executable, cases):
    payload = "".join(keys + "\n" for word, label, keys in cases)
    rows = subprocess.check_output([executable], input=payload, text=True).splitlines()
    scores = Counter()
    correct = {}
    for (word, label, keys), row in zip(cases, rows, strict=True):
        prefix, _, body = row.partition(" ")
        assert prefix == keys
        candidates = [item.split()[0] for item in body.split("|") if item.strip()]
        correct[word, label] = candidates[:1] == [word]
        for group in [label] if label == "clean" else [label, "damaged"]:
            scores[group, 0] += 1
            for limit in (1, 5, 15):
                scores[group, limit] += word in candidates[:limit]
    for label in sorted({label for label, limit in scores}):
        print(
            executable,
            label,
            [scores[label, limit] for limit in (1, 5, 15, 0)],
            flush=True,
        )
    assert len(correct) == len(cases)
    return correct


def paired(baseline, current, executable):
    assert baseline.keys() == current.keys()
    rng = Random(66905)
    for group in ("clean", "damaged"):
        differences = Counter()
        wins = losses = total = 0
        for (word, label), hit in current.items():
            if (group == "clean") != (label == "clean"):
                continue
            delta = int(hit) - int(baseline[word, label])
            differences[word] += delta
            wins += delta > 0
            losses += delta < 0
            total += 1
        if not total:
            continue
        clusters = list(differences.values())
        estimates = sorted(
            100 * sum(rng.choices(clusters, k=len(clusters))) / total
            for _ in range(3000)
        )
        print(
            executable,
            group,
            "gained",
            wins,
            "lost",
            losses,
            "delta pp",
            round(100 * (wins - losses) / total, 2),
            "sentence bootstrap 95%",
            round(estimates[75], 2),
            round(estimates[-76], 2),
            flush=True,
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--boundaries",
        action="store_true",
        help="Use the 600 development sentences for boundary errors",
    )
    parser.add_argument("executables", nargs="+")
    args = parser.parse_args()
    samples = boundary_suite() if args.boundaries else suite()
    baseline = report(args.executables[0], samples)
    for executable in args.executables[1:]:
        paired(baseline, report(executable, samples), executable)
