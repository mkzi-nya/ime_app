"""Alternative typing patterns on the same deterministic sentence partitions."""

from pathlib import Path
import random, runpy, sys

source = runpy.run_path(
    str(Path(__file__).with_name("dialogue.py")), run_name="noise_inputs"
)
rng = random.Random(145)
cases = []
for s, k in source["cases"][::5]:
    i, j = sorted(rng.sample(range(1, len(k) - 1), 2))
    extra = rng.choice("abcdefghijklmnopqrstuvwxyz")
    adjacent = "qwertyuiopasdfghjklzxcvbnm"
    sub = adjacent[(adjacent.index(k[i]) + 1) % 26]
    for variant in (
        k[:i] + extra + k[i:],
        k[:i] + k[i] + k[i:],
        k[:i] + sub + k[i + 1 :],
        k[:i] + sub + k[i + 1 : j] + k[j + 1 :],
        k[:i] + k[i + 1 : j] + k[j + 1 :],
    ):
        cases.append((s, variant))

if __name__ == "__main__":
    source["compare"](cases, sys.argv[2:])
