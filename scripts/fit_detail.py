import numpy as np, mlx.core as mx, mlx.nn as nn, mlx.optimizers as optim
from pathlib import Path
import random, subprocess, sys, argparse

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tests"))
from continuous import examples

parser = argparse.ArgumentParser()
parser.add_argument("--collector", type=Path)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
cases = [
    case
    for source, spec in [
        ("dialogue", "1400:1800"),
        ("noise", "3200:900"),
        ("dialogue", "400:1500:4:6"),
        ("noise", "1900:900:4:6"),
    ]
    for case in examples(source, spec)
]
assert len(cases) == 25500 and len({word for word, key in cases}) == 5100
reserved = {
    word
    for spec in ("4300:1900", "0:400:4:6", "0:400:14:20")
    for word, key in examples("dialogue", spec)
}
assert not reserved.intersection(word for word, key in cases)
folder = Path("detail_training")
folder.mkdir(exist_ok=True)
if args.collector:
    for part in range(6):
        payload = "".join(key + "\n" for word, key in cases[part::6])
        with (folder / f"out{part}").open("w") as candidates:
            subprocess.run(
                [str(args.collector.resolve()), str(folder / f"data{part}")],
                input=payload,
                text=True,
                stdout=candidates,
                check=True,
            )
rng = np.random.default_rng(812)
mx.random.seed(812)


def load(data, lines, truth):
    features = np.fromfile(data, "f").reshape(-1, 10, 88)
    labels = []
    for row, word in zip(open(lines), truth, strict=True):
        choices = [
            item.split()[0] for item in row.partition(" ")[2].split("|") if item.strip()
        ][:10]
        labels.append(choices.index(word) if word in choices else -1)
    assert len(features) == len(labels)
    return features, np.array(labels, dtype="i")


words = [word for word, key in cases]
held = set(random.Random(13).sample(sorted(set(words)), 800))
groups = [
    load(folder / f"data{part}", folder / f"out{part}", words[part::6])
    for part in range(6)
]
features, labels = map(np.concatenate, zip(*groups))
selected = np.array([word in held for part in range(6) for word in words[part::6]])
train = (~selected) & (labels >= 0)
valid = selected & (labels >= 0)


def encode(raw):
    return np.concatenate(
        [raw - raw[:, :1], np.broadcast_to(raw[:, :1], raw.shape)], axis=2
    )


trainrows = encode(features[train])
avg = trainrows.mean((0, 1))
scale = np.maximum(trainrows.std((0, 1)), 0.15)


def pack(raw, labels):
    return (
        mx.array(np.clip((encode(raw) - avg) / scale, -6, 6)),
        mx.array(np.where(raw[:, :, 5] > 0, 0.0, -1e4).astype("f")),
        mx.array(labels),
    )


inputs = pack(features[train], labels[train])
validation = pack(features[valid], labels[valid])
net = nn.Sequential(nn.Linear(176, 48), nn.ReLU(), nn.Linear(48, 1))
opt = optim.AdamW(0.003, weight_decay=0.05)


def loss(net, values, mask, labels):
    return nn.losses.cross_entropy(
        net(values).squeeze(-1) + mask, labels, reduction="mean"
    )


grad = nn.value_and_grad(net, loss)
best = 100


def hits(data):
    values, mask, labels = data
    scores = net(values).squeeze(-1) + mask
    return [
        int(((scores + mx.array([margin] + [0] * 9)).argmax(1) == labels).sum().item())
        for margin in (0, 0.5, 1, 1.5, 2)
    ]


print(
    "baseline",
    *[int((data[-1] == 0).sum().item()) for data in [validation]],
    flush=True,
)
for epoch in range(20):
    for batch in np.array_split(rng.permutation(train.sum()), 80):
        stats, deriv = grad(net, *(item[mx.array(batch)] for item in inputs))
        opt.update(net, deriv)
        mx.eval(net.parameters(), opt.state)
    validation_loss = loss(net, *validation).item()
    if validation_loss < best:
        best = validation_loss
        np.savez(
            folder / "rank.npz",
            avg=avg,
            scale=scale,
            first=np.array(net.layers[0].weight),
            bias=np.array(net.layers[0].bias),
            out=np.array(net.layers[2].weight),
        )
        print(
            epoch, validation_loss, *[hits(data) for data in [validation]], flush=True
        )


weights = np.load(folder / "rank.npz")
with open(args.output, "w") as output:
    for name, values in weights.items():
        print(
            "static constexpr float detail_"
            + name
            + "[]={"
            + ",".join(f"{float(value):.9e}f" for value in values.flatten())
            + "};",
            file=output,
        )
