// Whole-selection recall is separate from the incremental segmentation beam.
// A badly typed prefix must not discard a known sentence before the final key.
namespace recall {
static unordered_map<string, int> counts;
struct Example {
  string key, word;
  int uses;
  uint64_t bits;
};
static vector<Example> examples;
static bool dirty = true;
static uint64_t grams(const string &s) {
  uint64_t mask = 0;
  for (size_t i = 1; i < s.size(); i++)
    mask |= uint64_t(1) << ((s[i - 1] * 31 + s[i]) & 63);
  return mask;
}
static void rebuild() {
  if (!dirty)
    return;
  examples.clear();
  unordered_map<string, int> totals;
  for (auto &[k, w] : personal)
    totals[w] += max(1, counts[k]);
  set<string> added;
  for (auto &[k, w] : personal) {
    if (w.size() < 9 || k.size() < 8)
      continue;
    int uses = min(32, totals[w]);
    examples.push_back({k, w, uses, grams(k)});
    // A recorded selection may itself contain errors. Also match the roots
    // reconstructed from the selected characters, once per distinct sentence.
    if (!added.insert(w).second)
      continue;
    string canonical;
    for (size_t pos = 0; pos < w.size(); pos += 3) {
      auto it = habits::chars.find(w.substr(pos, 3));
      if (it == habits::chars.end()) {
        canonical.clear();
        break;
      }
      canonical += it->second.code;
    }
    if (canonical.size() >= 8 && canonical.size() <= 72 && canonical != k)
      examples.push_back({canonical, w, uses, grams(canonical)});
  }
  dirty = false;
}
// Banded optimal string alignment, with cheaper neighbouring keys and swaps.
static int distance(const string &a, const string &b, int limit) {
  int n = a.size(), m = b.size(), band = limit / 8;
  if (abs(n - m) > band)
    return 999;
  int rows[3][74];
  for (auto &r : rows)
    fill(r, r + 74, 999);
  for (int j = 0; j <= m; j++)
    rows[0][j] = j * 8;
  for (int i = 1; i <= n; i++) {
    int *curr = rows[i % 3], *prev = rows[(i - 1) % 3];
    int lo = max(1, i - band), hi = min(m, i + band);
    curr[lo - 1] = lo == 1 ? i * 8 : 999;
    curr[hi + 1] = 999;
    int best = 999;
    for (int j = lo; j <= hi; j++) {
      int sub = a[i - 1] == b[j - 1]                           ? 0
                : penalty[(int)a[i - 1]][(int)b[j - 1]] == 490 ? 6
                                                               : 10;
      curr[j] = min(prev[j - 1] + sub, min(prev[j], curr[j - 1]) + 8);
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
        curr[j] = min(curr[j], rows[(i - 2) % 3][j - 2] + 6);
      best = min(best, curr[j]);
    }
    if (best > limit + 6)
      return 999;
  }
  return rows[n % 3][m];
}
static void rank(const string &s, vector<Path> &paths) {
  if (s.size() < 8 || s.size() > 80 || personal.empty() ||
      s.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != string::npos)
    return;
  rebuild();
  auto bits = grams(s);
  int best = 999, err = 0, uses = 0;
  const Example *hit = nullptr;
  for (auto &ex : examples) {
    int len = min(s.size(), ex.key.size());
    int limit = min(64, len * (ex.uses >= 3 ? 3 : 2) + min(9, len / 2));
    if (abs(int(s.size()) - int(ex.key.size())) > limit / 8)
      continue;
    if (__builtin_popcountll(ex.bits & bits) < max(2, len / 5))
      continue;
    // Do not turn a still-in-progress prefix into a completed sentence.
    if (s.size() < ex.key.size() && ex.key.compare(0, s.size(), s) == 0)
      continue;
    // An extension of a remembered sentence is new input. Do not use
    // the growing edit budget of long sentences to swallow entire words.
    if (s.size() > ex.key.size()) {
      size_t extra = s.size() - ex.key.size();
      if (extra >= 5 || s.compare(0, ex.key.size(), ex.key) == 0)
        continue;
      if (extra >= 2) {
        // Allow unrelated mistypes away from the inserted span. Sweep
        // the split point in linear time, updating both flank costs.
        int errors = 0, budget = min(2, len / 18);
        for (size_t j = 0; j < ex.key.size(); ++j)
          errors += s[j + extra] != ex.key[j];
        int fewest = errors;
        for (size_t j = 0; j < ex.key.size(); ++j) {
          errors += (s[j] != ex.key[j]) - (s[j + extra] != ex.key[j]);
          fewest = min(fewest, errors);
        }
        if (fewest <= budget)
          continue;
      }
    }
    int d = distance(s, ex.key, limit);
    if (d > limit)
      continue;
    int cost = d - 2 * int(log2(ex.uses));
    if (cost < best || (cost == best && hit && ex.word < hit->word)) {
      hit = &ex;
      best = cost;
      err = d;
      uses = ex.uses;
    }
  }
  if (!hit)
    return;
  // Preserve an explicit change to one character in a learned phrase.
  if (err > 0 && !paths.empty() && paths.front().text == hit->word &&
      paths.front().restored) {
    for (auto it = paths.begin() + 1; it != paths.end(); ++it) {
      if (it->errors || it->text.size() != hit->word.size())
        continue;
      int changes = 0;
      string roots;
      for (size_t i = 0; i < it->text.size(); i += 3) {
        auto c = it->text.substr(i, 3);
        changes += hit->word.compare(i, 3, c) != 0;
        auto root = habits::chars.find(c);
        if (root == habits::chars.end()) {
          changes = 99;
          break;
        }
        roots += root->second.code;
      }
      if (changes == 1 && roots == s) {
        rotate(paths.begin(), it, it + 1);
        return;
      }
    }
  }
  if (!paths.empty() && paths.front().text == hit->word)
    return;
  bool exact = !paths.empty() && paths.front().errors == 0;
  bool promote =
      paths.empty() || (!exact && err <= int(s.size()) * (uses >= 3   ? 3
                                                          : uses == 2 ? 2
                                                                      : 1) +
                                             min(9, int(s.size() / 2)));
  paths.erase(remove_if(paths.begin(), paths.end(),
                        [&](auto &p) { return p.text == hit->word; }),
              paths.end());
  int index = promote || paths.empty() ? 0 : 1;
  paths.insert(paths.begin() + index,
               Path{-550 - err * 20, min(1 + int(s.size()) / 4, (err + 7) / 8),
                    hit->word, true});
  if (paths.size() > 15)
    paths.resize(15);
}
} // namespace recall
