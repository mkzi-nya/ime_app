// Included within bridge. Language models can merge spellings even when
// the user entered unambiguous roots. Preserve both readings as candidates.
#include "variant_roots.h"
static void matchVariant(const string &s, vector<Path> &paths) {
  if (paths.empty() || personal.count(s) || s.size() < 10 || roots.empty())
    return;
  const auto &p = paths.front();
  if (p.text.size() % 3 || p.text.size() < 9 || p.slip == repeatedSlip)
    return;
  string original;
  vector<pair<size_t, Id>> alternatives;
  for (size_t i = 0; i < p.text.size(); i += 3) {
    auto c = id(p.text, i);
    if (!codeById[c])
      return;
    original += *codeById[c];
    auto it = lower_bound(begin(forms), end(forms), make_pair(c, Id(0)));
    if (it != end(forms) && it->first == c && codeById[it->second] &&
        *codeById[c] != *codeById[it->second])
      alternatives.emplace_back(i, it->second);
  }
  if (alternatives.empty() || original == s)
    return;
  string proposed = p.text;
  for (auto [i, c] : alternatives)
    proposed.replace(i, 3, text.at(c));
  string stream;
  for (size_t i = 0; i < proposed.size(); i += 3)
    stream += *codeById[id(proposed, i)];
  if (stream != s) {
    if (alternatives.size() != 1 || original.size() == s.size() ||
        stream.size() != s.size())
      return;
    size_t offset = 0;
    for (size_t i = 0; i < alternatives.front().first; i += 3)
      offset += codeById[id(proposed, i)]->size();
    const auto &root = *codeById[alternatives.front().second];
    if (s.compare(offset, root.size(), root))
      return;
    int wrong = 0;
    for (size_t i = 0; i < s.size(); ++i)
      wrong += s[i] != stream[i];
    if (wrong > 2)
      return;
  }
  auto it = find_if(paths.begin(), paths.end(),
                    [&](const auto &a) { return a.text == proposed; });
  if (it != paths.end())
    rotate(paths.begin(), it, it + 1);
  else {
    Path adjusted = p;
    adjusted.text = std::move(proposed);
    if (stream == s)
      adjusted.errors = 0;
    paths.insert(paths.begin(), std::move(adjusted));
  }
}
