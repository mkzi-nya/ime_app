// Scores for competing characters between two aligned anchors.
static array<double, 20> localFeatures(const string &phrase, int at, Id c,
                                       float prob) {
  auto l = id(phrase, at - 3), r = id(phrase, at + 3);
  Id a = at >= 6 ? id(phrase, at - 6) : 0;
  Id b = at + 9 <= phrase.size() ? id(phrase, at + 6) : 0;
  auto &word = text.at(c);
  string alt = phrase;
  alt.replace(at, 3, word);
  // Candidate words recur across nearby hypotheses. Cache their segmentation
  // cost so local rescoring does not repeatedly walk the trie.
  static unordered_map<string, int> wordCosts;
  auto cachedWordCost = [&] {
    auto it = wordCosts.find(word);
    if (it != wordCosts.end()) return it->second;
    int value = segment(word);
    if (wordCosts.size() < 8192) wordCosts.emplace(word, value);
    return value;
  }();
  int left = spoken(l, c), right = spoken(c, r);
  int wl = weight(l, c), wr = weight(c, r);
  int repeated = 0;
  for (int j = 0; j < int(phrase.size()); j += 3)
    if (j != at && id(phrase, j) == c)
      ++repeated;
  double twoSided = (left >= 80 && right >= 80) ? 1.0 : 0.0;
  double threeWay = spoken(l, c, r) >= 120 ? 1.0 : 0.0;
  return {prob,
          segment(alt) / 500.,
          cachedWordCost / 500.,
          left / 200.,
          right / 200.,
          min(left, right) / 200.,
          spoken(l, c, r) / 200.,
          spoken(a, l, c) / 200.,
          spoken(c, r, b) / 200.,
          wl / 500.,
          wr / 500.,
          min(wl, wr) / 500.,
          weight(l, c, r) / 500.,
          weight(a, l, c) / 500.,
          weight(c, r, b) / 500.,
          double(c == l),
          double(c == r),
          double(repeated > 0), twoSided, threeWay};
}
