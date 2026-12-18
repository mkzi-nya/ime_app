#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
lua tests/wildcard.lua
mkdir -p build/tests
javac -encoding UTF-8 -d build/tests app/src/Calc.java tests/Numbers.java
java -cp build/tests cjtw.Numbers
python3 - <<'PY'
import json,pathlib
cfg=json.loads(pathlib.Path('defaults/ai.json').read_text())
for key in ('appid','appkey','appsecret'):
    assert not cfg['xfai'][key]
assert not cfg['openai']['apikey']
PY
