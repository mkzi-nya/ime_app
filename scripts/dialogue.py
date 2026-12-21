"""Build Chinese sentence evidence. Run in build/mainland with PYTHONPATH=lib."""

from collections import Counter
from pathlib import Path
import hashlib
import bz2, math, struct, re, zlib, opencc

# The Tatoeba export is rolling. Record the precise training snapshot.
# https://downloads.tatoeba.org/exports/per_language/cmn/cmn_sentences_detailed.tsv.bz2
digest = hashlib.sha256(Path("detailed.bz2").read_bytes()).hexdigest()
cc = opencc.OpenCC("s2tw")
counts = Counter()
seen = set()
authors = set()
with bz2.open("detailed.bz2", "rt") as source, open("heldout.txt", "w") as held:
    for line in source:
        sid, lang, raw, author, *_ = line.rstrip().split("\t")
        for s in re.findall("[一-鿿]{3,}", cc.convert(raw)):
            if s in seen:
                continue
            seen.add(s)
            if zlib.crc32(s.encode()) % 10 == 0:
                print(s, file=held)
                continue
            authors.add(author)
            for n in (2, 3):
                counts.update(s[i : i + n] for i in range(len(s) - n + 1))
slots = 1 << 19
table = bytearray(slots * 8)
used = 0
for word, n in counts.items():
    if n < 2:
        continue
    a, b, c = map(ord, word.ljust(3, "\0"))
    key = a << 32 | b << 16 | c
    pos = ((key * 11400714819323198485) & ((1 << 64) - 1)) >> 45
    while table[pos * 8 + 7]:
        pos = (pos + 1) % slots
    score = min(540, round((74 if c else 47) * math.log1p(n)))
    struct.pack_into("<Q", table, pos * 8, (key << 16) | score)
    used += 1
    if used > slots * 0.8:
        raise ValueError("table full")
Path("pack/cjtw.dialog").write_bytes(table)
Path("pack/Tatoeba-NOTICE.txt").write_text(
    "Mandarin sentence counts derived from Tatoeba, converted to traditional Chinese and aggregated. CC BY 2.0 FR https://creativecommons.org/licenses/by/2.0/fr/\nhttps://downloads.tatoeba.org/exports/per_language/cmn/cmn_sentences_detailed.tsv.bz2\nContributors: "
    + ", ".join(sorted(authors))
    + "\nSHA256 "
    + digest
    + "\n"
)
print(len(seen), used)

# Group frequent masked triples by their exact outer characters.
from collections import defaultdict

choices = defaultdict(list)
for gram, n in counts.items():
    if len(gram) == 3 and n >= 2:
        a, c, b = map(ord, gram)
        choices[a, b].append((n, c))
with open("pack/cjtw.cloze", "wb") as output:
    for (a, b), row in sorted(choices.items()):
        for n, c in sorted(row, reverse=True)[:12]:
            output.write(struct.pack("<4H", a, b, c, min(n, 65535)))
