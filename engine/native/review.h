#include "detail.h"
#include "detail_weights.h"
static constexpr float reviewMargin = 0.3f;
static void review(const string &keys, vector<Path> &paths) {
  if (paths.size() < 2 || keys.size() < 10 || windowModel.data.empty() ||
      !dialog || !costs || weights.empty() || personal.count(keys) ||
      hasLearnedSpan(keys, paths) ||
      paths.front().slip == repeatedSlip)
    return;
  if (!paths.front().errors || paths.front().text.size() < 15)
    return;
  auto &cache = sharedSentenceCache;
  array<float, 88> reference{};
  array<float, 10> scores;
  array<bool, 10> eligible{};
  scores.fill(-1e30f);
  for (int index = 0; index < min(size_t(10), paths.size()); ++index) {
    Path path = paths[index];
    if (path.text.size() % 3 || path.text.size() > 90)
      return;
    for (size_t pos = 0; pos < path.text.size(); pos += 3)
      if (!id(path.text, pos))
        return;
    if (index && removesSpan(paths.front().text, path.text))
      continue;
    if (!index &&
        (motorEvidence(keys, path.text) > 0 || slipGap(keys, path.text).second))
      return;
    path.restored = false;
    auto row = sentenceEvidence(keys, path, index, cache);
    auto extra = detail(keys, path.text);
    array<float, 88> values;
    copy(row.begin(), row.end(), values.begin());
    copy(extra.begin(), extra.end(), values.begin() + 56);
    if (!index && extra[12] >= 3 && !extra[13] && !extra[14])
      return;
    if (!index)
      reference = values;
    float inputs[176];
    for (int col = 0; col < 176; ++col) {
      float raw = col < 88 ? values[col] - reference[col] : reference[col - 88];
      inputs[col] =
          clamp((raw - detail_avg[col]) / detail_scale[col], -6.f, 6.f);
    }
    float score = 0;
    for (int unit = 0; unit < 48; ++unit) {
      float value = detail_bias[unit];
      for (int col = 0; col < 176; ++col)
        value += inputs[col] * detail_first[unit * 176 + col];
      score += max(0.f, value) * detail_out[unit];
    }
    scores[index] = score;
    eligible[index] = true;
  }
  vector<int> slots;
  for (int i = 0; i < min(size_t(10), paths.size()); ++i)
    if (eligible[i])
      slots.push_back(i);
  if (slots.size() < 2)
    return;
  vector<Path> original(paths.begin(), paths.begin() + min(size_t(10), paths.size()));
  auto descending = [&](int a, int b) { return scores[a] > scores[b]; };
  auto stable_order = [&](vector<int> values) {
    stable_sort(values.begin(), values.end(), descending);
    return values;
  };
  int best = -1;
  for (int i : slots)
    if (i && (best < 0 || scores[i] > scores[best]))
      best = i;
  bool promote = best >= 0 && scores[best] > scores[0] - reviewMargin;
  vector<int> rest;
  for (int i : slots)
    if ((promote && i != best) || (!promote && i))
      rest.push_back(i);
  rest = stable_order(rest);
  if (promote) {
    paths[0] = original[best];
    for (size_t i = 0; i < rest.size(); ++i)
      paths[slots[i + 1]] = original[rest[i]];
  } else {
    for (size_t i = 0; i < rest.size(); ++i)
      paths[slots[i + 1]] = original[rest[i]];
  }
}
