"""Compare identical held-out inputs under several decoders, from build/mainland."""

import random, subprocess, sys

rng = random.Random(171)
codes = {}
for line in open("pack/cjtw.roots"):
    w, k = line.split()
    codes.setdefault(w, k)
spec = sys.argv[1].split(":")
offset, total = map(int, spec[:2])
low, high = map(int, spec[2:]) if len(spec) == 4 else (7, 13)
sentences = [
    s.strip()
    for s in open("heldout.txt")
    if low <= len(s.strip()) <= high and all(c in codes for c in s.strip())
]
cases = []
dev = set(random.Random(171).sample(sentences, 200))
sentences = [s for s in sentences if s not in dev]
rng.shuffle(sentences)
for s in sentences[offset : offset + total]:
    roots = [codes[c] for c in s]
    k = "".join(roots)
    i, j = sorted(rng.sample(range(1, len(k) - 1), 2))
    while k[i] == k[i + 1] and len(set(k[1:])) > 1:
        i, j = sorted(rng.sample(range(1, len(k) - 1), 2))
    t = rng.randrange(1, len(roots) - 1)

    def replace(c):
        return rng.choice("abcdefghijklmnopqrstuvwxyz".replace(c, ""))

    cases.extend(
        [
            (s, x)
            for x in (
                k,
                k[:i] + k[i + 1 :],
                k[:i] + replace(k[i]) + k[i + 1 : j] + replace(k[j]) + k[j + 1 :],
                "".join(roots[:t])
                + "".join(map(replace, roots[t]))
                + "".join(roots[t + 1 :]),
                k[:i] + k[i + 1] + k[i] + k[i + 2 :],
            )
        ]
    )


def compare(cases, executables):
    for exe in executables:
        rows = subprocess.check_output(
            [exe], input="".join(k + "\n" for _, k in cases), text=True
        ).splitlines()
        scores = [[0, 0] for _ in range(5)]
        with open(exe + ".results", "w") as out:
            for i, ((s, k), line) in enumerate(zip(cases, rows, strict=True)):
                words = [x.split()[0] for x in line[len(k) + 1 :].split("|") if x]
                scores[i % 5][0] += words[:1] == [s]
                scores[i % 5][1] += s in words[:5]
                print(i % 5, s, k, *words[:5], file=out)
        print(exe, scores, flush=True)


if __name__ == "__main__":
    compare(cases, sys.argv[2:])
