"""Sentence recovery regressions for the local neural decoder."""

from pathlib import Path
import subprocess
import sys

cases = [
    ("明天早上記得叫我起床", "abmkajymyrsuhoamixtyhqigoruid"),
    ("還是改成下禮拜比較方便", "ywlvamyosuokqujmyiftwthqmqjppjjyckyhsomlk"),
    ("剛才那個檔案我忘記存了", "bulndhsqnlowjrdfbwjvdhqiyvpsfrdklndnn"),
    ("他從心底笑了出來", "opdhoooopihpmhhknnzgdoo"),
]
roots = dict(
    reversed(
        [line.split() for line in Path("pack/cjtw.roots").read_text().splitlines()]
    )
)
tests = {}
for phrase, key in cases:
    offset = 0
    damaged = []
    for i, char in enumerate(phrase):
        code = roots[char]
        observed = key[offset : offset + len(code)]
        if observed != code:
            assert all(a != b for a, b in zip(code, observed, strict=True))
            damaged.append(i)
        offset += len(code)
    assert offset == len(key) and len(damaged) == 1 and 0 < damaged[0] < len(phrase) - 1
    tests[key] = phrase
    tests["".join(roots[c] for c in phrase)] = phrase

# Mixed omissions and slips must not turn common alternatives into
# automatic replacements for supported words.
tests.update(
    {
        "hqiqylmklghbndsmhajjdqyrmmr": "我正在學習韓語",
        "hqisuvfmvmklgqjloybjjuzbqanrhgdionfnn": "我已經在捷運站門口等你了",
        "ymimnormavonfyrcruhapisadwpqmbkbvfgrwdnnrsqf": "上次跟你說的事情有結果了嗎",
        "hdphlgaldhrffhnn": "秘書被炒了",
        "hqitgdiopdmqoybhonn": "我對他失望了",
        "mfmwvcyybbrcijwj": "不要錯過公車",
        "hqihapinojndmfamyo": "我的名字不是",
        "yfikuonaohoygfnrbmdtge": "就像往常一樣",
        # One horizontal displacement plus an independent neighboring slip.
        "opdoannfnnyllhwjdoolchneagdiana": "他們玩牌來殺時間",
        "opdgiiiipihpmjhknnuudoo": "他從心底笑了出來",
        "opdppnlcmolwghapiohgomnrmowjrpjanlinvwhdnhs": "他比隊裡的任何一個人都優秀",
        # A damaged root was split into multiple characters.
        "niymwslmykmebonfyrsucygunkpblboooj": "外面下大雨你記得帶傘",
        "onfgihabhqiqaugpdyjoamgbojiimimno": "你幫我把地址再傳一次",
    }
)

for exe in sys.argv[1:]:
    lines = subprocess.check_output(
        [exe], input="".join(key + "\n" for key in tests), text=True
    ).splitlines()
    for (key, expected), row in zip(tests.items(), lines, strict=True):
        prefix, _, tail = row.partition(" ")
        assert prefix == key
        words = [item.split()[0] for item in tail.split("|") if item.strip()]
        assert words[:1] == [expected], (expected, key, words[:3])
    print(exe, len(tests), "context regressions passed")
