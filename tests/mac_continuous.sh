#!/usr/bin/env bash
# Local decoder benchmark only. Run from a prepared build/mainland directory.
# Model inputs are described in scripts/convert_mlm.py. The test partitions
# come from scripts/dialogue.py, not from the user's selection history.
set -eu
cd "$(dirname "$0")/../build/mainland"
mlx_root="${MLX_ROOT:-/opt/homebrew/opt/mlx}"
test -s pack/cjtw.fp16
test -s pack/cjtw.dialog
test -s pack/cjtw.cloze
test -s heldout.txt
flags=(-std=c++20 -O3 -I"$mlx_root/include" -L"$mlx_root/lib" -Wl,-rpath,"$mlx_root/lib" -lmlx -framework Accelerate -DCJ_MLM -DCJ_LARGE -DCJ_METAL -DACCELERATE_NEW_LAPACK)
clang++ "${flags[@]}" -DCLI ../../engine/native/engine.cpp -o local-decoder
for suite in anchored variants omissions habits learned recall typing; do
    clang++ "${flags[@]}" "../../tests/$suite.cpp" -o "local-$suite"
    "./local-$suite"
done
python3 ../../tests/context_targets.py ./local-decoder
python3 ../../tests/chat_stress.py ./local-decoder
python3 ../../tests/dropout.py ./local-decoder
python3 ../../tests/context_recovery.py ./local-decoder
python3 ../../tests/keyboard_context.py ./local-decoder
python3 ../../tests/continuous.py ./local-decoder local-fixed.jsonl
python3 ../../tests/continuous.py ./local-decoder local-independent.jsonl --independent
clang++ "${flags[@]}" -DMEASURE_STARTUP ../../tests/latency.cpp -o local-latency
python3 - <<'PY' > local-prefixes.txt
import json
for i,line in enumerate(open("local-fixed.jsonl")):
    if i%101==0:print(json.loads(line)[1])
PY
./local-latency < local-prefixes.txt
clang++ "${flags[@]}" ../../tests/prefix_equivalence.cpp -o local-prefix-check
./local-prefix-check < local-prefixes.txt
python3 ../../tests/continuous.py ./local-decoder local-short.jsonl --short
python3 ../../tests/continuous.py ./local-decoder local-long.jsonl --long
python3 ../../tests/coverage.py --full local-fixed.jsonl local-independent.jsonl local-short.jsonl local-long.jsonl
