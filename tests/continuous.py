"""Run from build/mainland. Evaluate fixed and independent partitions separately."""

import argparse
import json
import runpy
import subprocess
import sys
from pathlib import Path


def examples(test, group):
    previous = sys.argv
    try:
        sys.argv = [test, group]
        return runpy.run_path(str(Path(__file__).with_name(test + ".py")))["cases"]
    finally:
        sys.argv = previous


def measure(exe, groups, filename):
    blocks = []
    for name, group in groups:
        block = examples(name, group)
        assert len(block) == 5 * int(group.split(":")[1])
        blocks.append(block)
    cases = blocks[0] + blocks[1]
    trained = {
        s for s, _ in examples("dialogue", "1400:1800") + examples("noise", "3200:900")
    }
    assert not trained.intersection(w for w, _ in cases)
    proc = subprocess.run(
        [exe],
        input="".join(k + "\n" for w, k in cases),
        capture_output=True,
        text=True,
        check=True,
    )
    by_type = [[0, 0, 0, 0] for _ in range(10)]
    with open(filename, "w") as out:
        for i, ((word, key), row) in enumerate(
            zip(cases, proc.stdout.splitlines(), strict=True)
        ):
            prefix, _, items = row.partition(" ")
            assert prefix == key
            candidates = [item.split() for item in items.split("|") if item]
            score = by_type[i % 5 + 5 * (i >= len(blocks[0]))]
            score[3] += 1
            for j, n in enumerate((1, 5, 15)):
                score[j] += any(t == word for t, *_ in candidates[:n])
            print(json.dumps([word, key, candidates], ensure_ascii=False), file=out)
    print(by_type)
    print("top 1 / 5 / 15 / cases", list(map(sum, zip(*by_type))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("decoder")
    parser.add_argument("output")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--independent", action="store_true")
    mode.add_argument("--long", action="store_true", help="14 to 20 characters")
    mode.add_argument("--short", action="store_true", help="4 to 6 characters")
    args = parser.parse_args()
    groups = (
        [("dialogue", "5300:540"), ("noise", "5840:360")]
        if args.independent
        else [("dialogue", "4300:600"), ("noise", "4900:400")]
    )
    if args.long or args.short:
        span = "14:20" if args.long else "4:6"
        groups = [("dialogue", f"0:240:{span}"), ("noise", f"240:160:{span}")]
    measure(args.decoder, groups, args.output)
