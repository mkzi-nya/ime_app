"""Report top-1/5/15 by input length and error pattern from continuous.py."""
import json
import sys
from collections import defaultdict

patterns = ("clean", "omission", "two substitutions", "whole root", "swap",
            "extra", "repeat", "adjacent", "mixed", "two omissions")
counts = defaultdict(lambda: [0, 0, 0, 0])
seen = set()
files = sys.argv[1:]
verify = files[:1] == ["--full"]
if verify:
    from continuous import examples
    files = files[1:]
    assert len(files) == 4, "expected fixed, independent, short and long"
    partitions = [
        ("4300:600", "4900:400"),
        ("5300:540", "5840:360"),
        ("0:240:4:6", "240:160:4:6"),
        ("0:240:14:20", "240:160:14:20"),
    ]
for index_file, filename in enumerate(files):
    with open(filename) as source:
        data = [json.loads(line) for line in source]
    assert data and len(data) % 5 == 0
    if verify:
        a, b = partitions[index_file]
        expected = examples("dialogue", a) + examples("noise", b)
        assert [(w, k) for w, k, _ in data] == expected, filename
    for i in range(0, len(data), 5):
        word = data[i][0]
        assert word not in seen and all(x[0] == word for x in data[i:i+5])
        seen.add(word)
        for j, (_, _, paths) in enumerate(data[i:i+5]):
            pattern = j + 5 * (i >= len(data) * 3 // 5)
            words = [path[0] for path in paths]
            for group in ("total", patterns[pattern], f"length {len(word):02d}"):
                row = counts[group]
                for index, limit in enumerate((1, 5, 15)):
                    row[index] += word in words[:limit]
                row[3] += 1
if verify:
    assert len(seen) == 2700 and counts["total"][3] == 13500
for group, row in sorted(counts.items()):
    print(f"{group:20}", *row, f"{100*row[0]/row[3]:.2f}%")
