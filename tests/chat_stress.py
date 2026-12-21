"""Extra informal and technical phrases, reported separately from heldout.txt."""
from pathlib import Path
from random import Random
import subprocess
import sys

samples = """
你到樓下再傳訊息給我
幫我看一下這個要怎麼改
我手機剛剛又沒電了
等我下班再一起吃晚餐
這個時間應該還來得及
明天早上記得叫我起床
還是改成下禮拜比較方便
我想先把手上的事情做完
外面下大雨你記得帶傘
我已經在捷運站門口等你了
怎麼每次都會遇到這種問題
我真的不知道你在說什麼
我以為你今天不用上班
上次跟你說的事情有結果了嗎
你幫我把地址再傳一次
你看看這樣子會不會比較順
不好意思我可能會晚一點到
剛才那個檔案我忘記存了
你先吃不用等我回來
我回家之後再打電話給你
這個輸入法還是有點卡
我按了空格之後候選就消失了
鍵盤切換回來的時候高度不對
我要的是可以連續撤銷的功能
更新之前先備份一下設定檔
為什麼切換輸入法需要按兩次
這句話的最後兩個字不見了
現在這個版本能不能直接安裝
等測試都通過之後再告訴我
我想知道這次修好了哪些問題
""".split()
codes = {}
for row in Path("pack/cjtw.roots").read_text().splitlines():
    char, root = row.split()
    codes.setdefault(char, root)
rng = Random(8264)
keys, expected = [], []
for sentence in samples:
    roots = [codes[c] for c in sentence]
    for i in range(len(roots) - 1):
        parts = roots.copy()
        if i:
            parts[i] = "".join(
                rng.choice("abcdefghijklmnopqrstuvwxyz".replace(c, ""))
                for c in roots[i]
            )
        keys.append("".join(parts))
        expected.append((sentence, bool(i)))
for exe in sys.argv[1:]:
    rows = subprocess.check_output(
        [exe], input="\n".join(keys) + "\n", text=True
    ).splitlines()
    stats = [[0, 0, 0], [0, 0, 0]]
    for (target, noisy), key, result in zip(expected, keys, rows, strict=True):
        prefix, _, tail = result.partition(" ")
        assert prefix == key
        words = [item.split()[0] for item in tail.split("|") if item]
        score = stats[noisy]
        score[0] += words[:1] == [target]
        score[1] += target in words[:5]
        score[2] += 1
        if not noisy and words[:1] != [target]:
            print("clean miss", target, words[:1])
    print(exe, "clean / whole character", stats, flush=True)
