"""Run from build/ with python3 ../tests/sentences.py ./decoder."""

import random, subprocess, sys

rng = random.Random(811)

codes = {}
for line in open("pack/cjtw.dict.yaml"):
    parts = line.strip().split("\t")
    if len(parts) == 3 and len(parts[0]) == 1:
        codes.setdefault(parts[0], parts[1])
sentences = "我喜歡妳 我喜歡你 我愛你 我不知道你在說什麼 你今天晚上有空嗎 我明天早上要去上班 祝你生日快樂 我們一起去吃飯 我想要喝咖啡 這個輸入法很好用 你在做什麼 我很高興認識你 今天的天氣很好 我想去台灣旅行 不好意思請問一下 我覺得這樣很好 沒有問題謝謝你 我們明天再見 我現在正在工作 請問你有沒有時間".split()
cases = []
for w in sentences:
    k = [codes[c] for c in w]
    for i in range(len(k) - 1):
        cases.append(
            (
                w,
                (
                    "".join(k)
                    if not i
                    else "".join(k[:i])
                    + "".join(
                        rng.choice("abcdefghijklmnopqrstuvwxyz".replace(c, ""))
                        for c in k[i]
                    )
                    + "".join(k[i + 1 :])
                ),
                i,
            )
        )
for exe in sys.argv[1:]:
    res = subprocess.check_output(
        [exe], input="".join(k + "\n" for w, k, i in cases), text=True
    ).splitlines()
    stats = [0] * 4
    for (w, k, i), line in zip(cases, res):
        words = [x.split()[0] for x in line[len(k) + 1 :].split("|") if x]
        if not i:
            stats[0] += words[:1] == [w]
        else:
            stats[1] += words[:1] == [w]
            stats[2] += w in words[:5]
            stats[3] += 1
            if exe == sys.argv[-1] and w not in words[:5]:
                print(w[:i] + "[" + w[i] + "]" + w[i + 1 :], words[:1])
    print(exe, stats)
