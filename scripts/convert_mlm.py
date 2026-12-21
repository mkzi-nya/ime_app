"""Convert local weights for CPU and Metal, from build/mainland.
bert.model.safetensors: google-bert/bert-base-chinese, model.safetensors
tiny.vocab.txt: uer/roberta-tiny-wwm-chinese-cluecorpussmall, vocab.txt
"""

import numpy as np, opencc, hashlib, json, struct
from pathlib import Path

model = Path("bert.model.safetensors").read_bytes()
assert (
    hashlib.sha256(model).hexdigest()
    == "3404a1ffd8da507042e8161013ba2a4fc49858b4e3f8fbf5ce5724f94883aec3"
)
base = 8 + struct.unpack_from("<Q", model)[0]
header = json.loads(model[8:base])


def weight(key):
    t = header[
        key.replace("LayerNorm.weight", "LayerNorm.gamma").replace(
            "LayerNorm.bias", "LayerNorm.beta"
        )
    ]
    assert t["dtype"] == "F32"
    return np.frombuffer(
        model,
        dtype="<f4",
        offset=base + t["data_offsets"][0],
        count=np.prod(t["shape"]),
    ).reshape(t["shape"])


assert (
    hashlib.sha256(Path("tiny.vocab.txt").read_bytes()).hexdigest()
    == "45bbac6b341c319adc98a532532882e91a9cefc0329aa57bac9ae761c27b291c"
)
vocab = Path("tiny.vocab.txt").read_text().rstrip("\n").split("\n")
ids = {c: i for i, c in enumerate(vocab)}
cc = opencc.OpenCC("t2s")
mapping = np.full(65536, 100, dtype="<u2")
for i in range(0x3400, 0xA000):
    mapping[i] = ids.get(cc.convert(chr(i)), 100)
with open("pack/cjtw.large", "wb") as out:
    out.write(b"CJMLM012")
    mapping.tofile(out)

    def put(name):
        weight(name).tofile(out)

    def layer(p):
        put(p + ".weight")
        put(p + ".bias")

    put("bert.embeddings.word_embeddings.weight")
    (
        weight("bert.embeddings.position_embeddings.weight")[:40]
        + weight("bert.embeddings.token_type_embeddings.weight")[0]
    ).tofile(out)
    layer("bert.embeddings.LayerNorm")
    for i in range(12):
        p = f"bert.encoder.layer.{i}."
        for suffix in ("weight", "bias"):
            for key in ("query", "key", "value"):
                put(p + "attention.self." + key + "." + suffix)
        for key in (
            "attention.output.dense",
            "attention.output.LayerNorm",
            "intermediate.dense",
            "output.dense",
            "output.LayerNorm",
        ):
            layer(p + key)
    layer("cls.predictions.transform.dense")
    layer("cls.predictions.transform.LayerNorm")
    put("cls.predictions.bias")
    assert out.tell() == 407836200
# The memory-mapped GPU copy is stored at the precision of the compute graph.
with open("pack/cjtw.fp16", "wb") as out:
    out.write(b"CJFP0012")
    mapping.tofile(out)
    floats = np.memmap("pack/cjtw.large", dtype="<f4", mode="r", offset=131080)
    floats.astype("<f2").tofile(out)
    assert out.tell() == 203983640
