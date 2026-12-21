"""Supplemental test of unfamiliar sentences using the established error mix.

Run from build/mainland. These ranges are outside the ranking and gap training
partitions, the 2,700-sentence benchmark and the development sentences.
Report the groups separately, since their length mix differs from the benchmark.
"""

from pathlib import Path
import sys
import subprocess
from continuous import examples


def phrases(spec):
    return {word for word, _ in examples("dialogue", spec)}


reserved = set()
for spec in ("1400:2700", "400:2400:4:6", "4300:1900", "0:400:4:6", "0:400:14:20"):
    reserved.update(phrases(spec))
for name in ("trainkeys", "shorttrainkeys"):
    if Path(name).exists():
        reserved.update(line.split()[1] for line in Path(name).read_text().splitlines())

groups = []
for label, first, second in (
    ("short", "2800:58:4:6", "2858:38:4:6"),
    ("medium", "4100:120", "4220:80"),
    ("long", "400:98:14:20", "498:65:14:20"),
):
    data = examples("dialogue", first) + examples("noise", second)
    words = {w for w, k in data}
    assert len(words) == int(first.split(":")[1]) + int(second.split(":")[1])
    assert len(data) == 5 * len(words) and not (words & reserved)
    groups.append((label, data))
    reserved.update(words)

for exe in sys.argv[1:]:
    for label, data in groups:
        payload = "".join(k + "\n" for _, k in data)
        results = subprocess.check_output([exe], input=payload, text=True).splitlines()
        hits = [0, 0, 0]
        for (word, key), result in zip(data, results, strict=True):
            prefix, _, raw = result.partition(" ")
            assert prefix == key
            candidates = [x.split()[0] for x in raw.split("|") if x.strip()]
            for i, limit in enumerate((1, 5, 15)):
                hits[i] += word in candidates[:limit]
        print(exe, label, "top1/5/15", hits, "cases", len(data), flush=True)
