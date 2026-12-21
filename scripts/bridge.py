"""Build a compact local character model from the two installed dictionaries."""
from collections import Counter
from pathlib import Path
from math import log
import struct
from tw_forms import variants

counts = Counter()
for source in ['pack/cjtw.dict.yaml', 'wan.dict']:
    for line in Path(source).open():
        row = line.rstrip().split('\t')
        if len(row) != 3 or not row[-1].isdigit():
            continue
        word, _, freq = row
        n = int(freq)
        if n < 80 or not 2 <= len(word) <= 10:
            continue
        for size in (2, 3):
            for i in range(len(word) - size + 1):
                gram = word[i:i + size]
                if all(0x3400 <= ord(c) <= 0x9fff for c in gram):
                    for spelling in variants(gram):
                        counts[spelling] += n
with open('pack/cjtw.lm', 'wb') as output:
    for gram,n in counts.items():
        if n >= 500:
            output.write(struct.pack('<4H',ord(gram[0]),ord(gram[1]),
                                     ord(gram[2]) if len(gram)==3 else 0,
                                     round(100*log(n/250))))
