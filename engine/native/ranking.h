// Included within bridge. Features are shared with the offline trainer.
static auto features(const string &s, const Path &p, int pos, int fit,
                     const vector<Id> &v, int cost, int coherence) {
  int pair = 0, tri = 0, unknown = 0, broken = 0, isolated = 0, rare = 0;
  string canonical;
  canonical.reserve(s.size() + 4);
  size_t offset = 0;
  int run = 0, longest = 0, shortRoots = 0;
  int shortest = 100, unsupported = 0;
  int firstBad = -1, lastBad = -1;
  int weak = 0;
  int mismatches = 0, badChars = 0, near = 0;
  bool valid = true;
  for (size_t i = 0; i < v.size(); ++i) {
    auto root = codeById[id(p.text, 3 * i)];
    if (!root)
      valid = false;
    else {
      canonical += *root;
      run = root->size() == 1 ? run + 1 : 0;
      longest = max(longest, run);
      shortRoots += root->size() == 1;
      bool damaged = false;
      for (char c : *root) {
        if (offset < s.size() && s[offset] != c) {
          if (firstBad < 0)
            firstBad = offset;
          lastBad = offset;
          ++mismatches;
          damaged = true;
          near += penalty[int(s[offset])][int(c)] <= 490;
        }
        ++offset;
      }
      badChars += damaged;
    }
    int l = i ? spoken(v[i - 1], v[i]) : 0;
    int r = i + 1 < v.size() ? spoken(v[i], v[i + 1]) : 0;
    int wl = i ? weight(v[i - 1], v[i]) : 0;
    int wr = i + 1 < v.size() ? weight(v[i], v[i + 1]) : 0;
    shortest = min(shortest, max(l, r));
    unsupported += !l && !r;
    weak += max(wl, wr) < 300;
    if (i) {
      int w = spoken(v[i - 1], v[i]);
      pair += w;
      if (!w)
        ++unknown;
      if (!w && !weight(v[i - 1], v[i])) {
        ++broken;
        if (i + 1 < v.size() && !spoken(v[i], v[i + 1]) &&
            !weight(v[i], v[i + 1]))
          ++isolated;
      }
      if (i >= 2)
        tri += spoken(v[i - 2], v[i - 1], v[i]);
    }
    if (!next.count(v[i]) && !prior.count(v[i]))
      ++rare;
  }
  bool aligned = valid && offset == s.size();
  // A short edit alignment across word boundaries. Count omissions
  // separately from substitutions and preserve exact runs on both sides.
  size_t left = 0, right = 0, limit = min(s.size(), canonical.size());
  while (left < limit && s[left] == canonical[left])
    ++left;
  while (right + left < limit &&
         s[s.size() - 1 - right] == canonical[canonical.size() - 1 - right])
    ++right;
  int diff = int(canonical.size()) - int(s.size());
  bool twoMissing = false, oneEach = false, repeat = false;
  if (valid && diff == 2) {
    size_t j = 0;
    for (char c : canonical)
      if (j < s.size() && s[j] == c)
        ++j;
    twoMissing = j == s.size();
  }
  if (valid && diff == 1 && left + right < limit) {
    size_t a = left + 1;
    while (a < s.size() && s[a] == canonical[a])
      ++a;
    size_t b = left;
    while (b < s.size() && s[b] == canonical[b + 1])
      ++b;
    oneEach = a + right >= s.size() || b + right + 1 >= s.size();
  }
  if (valid && diff == -1 && fit == 290 && left)
    repeat = s[left] == s[left - 1];
  return array<double, 40>{
      p.score / 500.,
      double(p.errors),
      double(p.restored),
      double(pos == 0),
      double(pos),
      double(v.size()),
      double(pair) / 200,
      double(tri) / 200,
      double(unknown),
      double(broken),
      double(isolated),
      double(rare),
      cost / 1000.,
      coherence / 400.,
      double(aligned),
      double(aligned && badChars == 1),
      double(aligned && mismatches == 2),
      double(aligned && mismatches == 1),
      double(aligned && mismatches <= 4 ? near : 0),
      double(fit == 340),
      double(fit == 290),
      double(fit == 850),
      double(fit == 1200),
      double(fit == twoSlips),
      double(shortRoots),
      double(longest),
      double(shortest) / 100,
      double(unsupported),
      double(weak),
      double(twoMissing),
      double(oneEach),
      double(repeat),
      double(diff == 1),
      double(diff == 2),
      double(diff == -1),
      double(min(5, abs(diff))),
      double(min(size_t(10), limit - left - right)),
      double(aligned && mismatches > 2 && badChars == 1),
      double(aligned && lastBad >= 0 && lastBad - firstBad + 1 == mismatches),
      double(aligned ? min(6, mismatches) : 6)};
}
