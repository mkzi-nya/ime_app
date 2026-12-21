"""Build a local Rime supplement from Wanxiang and pinned rime-ice cn_dicts."""
from pathlib import Path
import opencc
from tw_forms import variants

cc = opencc.OpenCC("s2t")
source = Path('../pack/cjtw.dict.yaml')
roots, known, additions = {}, set(), {}
for line in source.open():
    row = line.rstrip().split('\t')
    if len(row) == 3:
        known.add(row[0])
        if len(row[0]) == 1:
            roots.setdefault(row[0], row[1])

def add(w, score):
    if w in known or not 2 <= len(w) <= 8 or len(set(w)) < 2:
        return
    if all(c in roots for c in w):
        additions[w] = max(score, additions.get(w, 0))

for line in Path('wan.dict').open():
    row = line.rstrip().split('\t')
    if len(row) != 3 or not row[2].isdigit():
        continue
    w, n = row[0], int(row[2])
    if n >= 175:
        known.add(w)
        for form in variants(w):
            add(form, min(6500,n))
    elif n >= 90 and len(w) >= 3:
        add(w, 40)
print('Wanxiang',len(additions),flush=True)
for name in ('base','ext'):
    src = Path(name+'.dict')
    data = src.read_bytes()
    for line in data.decode().splitlines():
        row = line.rstrip().split('\t')
        if len(row)!=3 or not row[2].isdigit() or not 2<=len(row[0])<=8:
            continue
        word, n = row[0], int(row[2])
        if len(set(word))<2 or n<10 or any(c in word for c in '〇零一二三四五六七八九十') and sum(c in '〇零一二三四五六七八九十' for c in word)>2:
            continue
        for form in variants(cc.convert(word)):
            add(form, min(3000, max(35,n//4)) if name=='base' else 40)
    print(name,len(additions),flush=True)
for word in """內卷 卷王 內卷化 太卷了 裏面 裡面 軟件開發 互聯網大廠 網約車司機 手機軟件 打開軟件 公交站臺 微信小程序 微信支付 微信羣 微信群 微信視頻 視頻通話 刷短視頻 發朋友圈 發個消息 點個外賣 取快遞 快遞櫃 高鐵站 身份證號碼 屏幕截圖 登錄賬號 賬號密碼 掃碼支付 二維碼付款 短信驗證碼 打工人 搞抽象 情緒價值 鬆弛感 搭子 摸魚 破大防 顯眼包 真離譜 這也太離譜了 你在幹啥 我服了 不好說 確實是這樣 真的假的 有點東西 說實話 怎麼回事 沒事兒 請稍等一下 到時候再說 記得回消息""".split():
    add(word,1300)
with Path('pack/cjtw.dict.yaml').open('w') as out:
    out.write(source.read_text().rstrip()+'\n')
    for word,score in sorted(additions.items()):
        if word not in known:
            print(word,' '.join(roots[c] for c in word),score,sep='\t',file=out)
print('new',len(additions.keys()-known))
