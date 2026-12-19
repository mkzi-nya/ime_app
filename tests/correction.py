"""Run from build/ with python3 ../tests/correction.py ./decoder."""

import random, subprocess, sys, time

codes = {}
for line in open("pack/cjtw.dict.yaml"):
    parts = line.strip().split("\t")
    if len(parts) == 3 and len(parts[0]) == 1:
        codes.setdefault(parts[0], parts[1])
cases = []
for (
    text
) in """我喜歡妳 我知道 我不知道 真的很喜歡 我們一起 今天晚上 明天早上 沒有問題 非常感謝 謝謝你 不好意思 對不起 生日快樂 新年快樂 甚麼時候 什麼時候 你在做什麼 可以嗎 請問一下 沒有關係 我覺得 這個問題 輸入法 手機鍵盤 台灣 臺灣 中華民國 電腦 網路 公司 學校 朋友 工作 時間 世界 資料 安全 現在 開始 需要 可能 一定 知道 喜歡 歡迎""".split():
    key = "".join(codes[c] for c in text)
    cases.append((0, key, text))
    for n in range(1, 4):
        if len(key) < n * 3:
            continue
        for seed in range(3):
            rng = random.Random(text + str(n) + str(seed))
            s = list(key)
            for i in sorted(rng.sample(range(len(s) - 1), n), reverse=True):
                op = rng.randrange(4)
                if op == 0:
                    del s[i]
                elif op == 1:
                    s.insert(i, s[i])
                elif op == 2:
                    s[i], s[i + 1] = s[i + 1], s[i]
                else:
                    s[i] = rng.choice("abcdefghijklmnopqrstuvwxyz")
            cases.append((n, "".join(s), text))
start = time.monotonic()
data = "".join(k + "\n" for _, k, _ in cases) + "hqigryrtgmovnf\nttmdvnd\n"
lines = subprocess.check_output([sys.argv[1]], input=data, text=True).splitlines()
print(round(time.monotonic() - start, 3), "seconds")
for n in range(4):
    hits = []
    for (e, k, w), line in zip(cases, lines):
        if n != e:
            continue
        result = [p.split()[0] for p in line[len(k) + 1 :].split("|") if p]
        hits.append(result.index(w) + 1 if w in result else 999)
    print(n, len(hits), [sum(h <= limit for h in hits) for limit in (1, 5, 15)])
for line, w in zip(lines[-2:], ["我喜歡妳", "並不好"]):
    assert line.split()[1] == w, line[:100]
