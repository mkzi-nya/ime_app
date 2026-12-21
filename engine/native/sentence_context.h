using SentenceRow = array<double, 56>;
// The model only sees six tokens on each side. Include padding and
// the scored token so that equal text at different offsets stays distinct.
// Bound memory across keystrokes and never retain references into paths.
struct WindowCache {
  struct Entry {
    array<uint16_t, 13> tokens{};
    double likelihood = 0, margin = 0;
  };
  array<Entry, 2048> table{};
  Entry &slot(const array<uint16_t, 13> &tokens) {
    uint32_t hash = 2166136261u;
    for (auto value : tokens)
      hash = (hash ^ value) * 16777619u;
    return table[hash >> 21];
  }
};
static SentenceRow sentenceEvidence(const string &s, const Path &p, int index,
                                    WindowCache &cache) {
  const auto &w = p.text;
  vector<Id> v;
  auto &m = windowModel;
  double sum = 0, worst = 0, clipped = 0, low = 0, likely = 0, margin = 0,
         missing = 0, count = 0;
  double left = 0, right = 0, rare = 0;
  int pairs = 0, tri = 0;
  for (int j = 0; j + 3 <= w.size(); j += 3) {
    Id c = id(w, j);
    v.push_back(c);
    if (j >= 3)
      pairs += weight(v[v.size() - 2], c);
    if (j >= 6)
      tri += weight(v[v.size() - 3], v[v.size() - 2], c);
    if (!j || j + 3 == w.size())
      continue;
    auto code = codeById[c];
    if (!code || code->size() > 5 || !m.ids[c]) {
      missing++;
      continue;
    }
    int width = code->size();
    array<uint16_t, 13> tokens;
    for (int i = 0; i < 13; ++i) {
      int pos = j + 3 * (i - 6);
      tokens[i] = pos < 0 ? 1 : pos >= int(w.size()) ? 2 : m.ids[id(w, pos)];
    }
    auto &cached = cache.slot(tokens);
    double lp, relative;
    if (cached.tokens == tokens) {
      lp = cached.likelihood;
      relative = cached.margin;
    } else {
      auto z = m.infer(w, j, width);
      if (z.empty())
        continue;
      double logit = z[m.ids[c]];
      float peak = -1e9;
      for (auto k : m.byLen[width])
        peak = max(peak, z[k]);
      double norm = 0;
      for (auto k : m.byLen[width])
        norm += expf(z[k] - peak);
      relative = logit - peak;
      lp = relative - log(norm);
      cached = {tokens, lp, relative};
    }
    count++;
    sum += lp;
    worst = min(worst, lp);
    clipped += max(-7., lp);
    low += lp < -7;
    likely += lp > -.5;
    margin += min(0., relative);
    if (j == 3)
      left = lp;
    if (j + 6 == w.size())
      right = lp;
    rare += lp < -10;
  }
  auto old = features(s, p, index, evidence(s, w), v, segment(w), fluency(v));
  SentenceRow f{};
  copy(old.begin(), old.end(), f.begin());
  double tail[] = {sum / 5,
                   worst,
                   clipped / 5,
                   low,
                   likely,
                   margin / 5,
                   missing,
                   count,
                   left,
                   right,
                   rare,
                   sum / max(1., count),
                   pairs / 500.,
                   tri / 500.,
                   double(index == 1),
                   double(index == 2)};
  copy(begin(tail), end(tail), f.begin() + 40);
  return f;
}

#include "contrast_weights.h"
#include "sentence_weights.h"
// Score relative evidence and the strength of the reference reading jointly.
static float contrastScore(const SentenceRow &x, const SentenceRow &reference) {
  array<float, 112> z;
  for (size_t j = 0; j < z.size(); ++j) {
    float raw =
        j < 56 ? float(x[j]) - float(reference[j]) : float(reference[j - 56]);
    z[j] = clamp((raw - contrast_mean[j]) / contrast_std[j], -5.f, 5.f);
  }
  float total = 0;
  for (size_t i = 0; i < 32; ++i) {
    float a = contrast_b[i];
    for (size_t j = 0; j < 112; ++j)
      a += z[j] * contrast_a[i * 112 + j];
    total += max(a, 0.f) * contrast_o[i];
  }
  return total;
}
// Check the candidate against all typed keys. One coherent horizontal
// shift can account for a whole root, even with one unrelated nearby slip.
static double motorEvidence(const string &s, const string &word) {
  size_t off = 0;
  int span = 0, slips = 0;
  for (size_t j = 0; j < word.size(); j += 3) {
    auto code = codeById[id(word, j)];
    if (!code || off + code->size() > s.size())
      return 0;
    int direction = 0, bad = 0;
    for (unsigned char c : *code) {
      unsigned char key = s[off++];
      if (key == c)
        continue;
      if (key >= 128 || c >= 128 || penalty[key][c] > 490)
        return 0;
      int d = offsets[key][c];
      if (!bad)
        direction = d;
      if (direction != d)
        direction = 0;
      ++bad;
    }
    if (bad == 1) {
      if (++slips > 1)
        return 0;
    }
    if (bad >= 2) {
      if (span || bad != code->size() || !direction)
        return 0;
      span = bad;
    }
  }
  return off == s.size() && span ? 1.45 * (span - 1) : 0;
}
static WindowCache sharedSentenceCache;
static void compareSentences(const string &s, vector<Path> &paths,
                             size_t added) {
  if (windowModel.data.empty() || !dialog || weights.empty() || !costs ||
      paths.size() < 2 || s.size() < 10 || paths.front().text.size() < 12 ||
      personal.count(s) || paths.front().slip == repeatedSlip)
    return;
  // Decoder calls are serialized by the engine. All entries depend only
  // on the immutable token vocabulary and weights loaded at initialization.
  auto &cache = sharedSentenceCache;
  size_t limit = min(paths.size(), size_t(5) + added), best = 0;
  SentenceRow reference{};
  double threshold = 0;
  for (size_t i = 0; i < limit; ++i) {
    auto &p = paths[i];
    if (p.text.size() % 3 || p.text.size() > 90)
      return;
    for (size_t j = 0; j < p.text.size(); j += 3)
      if (!id(p.text, j))
        return;
    const auto &top = paths.front();
    if (i && !top.errors) {
      // Grammar collapses pronoun spellings, but a literal input still
      // distinguishes them. Never let the scorer choose another spelling.
      if (top.text.size() == p.text.size()) {
        auto neutral = [](Id c) {
          return c == u'妳' || c == u'祢'                 ? Id(u'你')
                 : c == u'牠' || c == u'祂' || c == u'她' ? Id(u'他')
                                                          : c;
        };
        size_t j = 0;
        while (j < p.text.size() &&
               neutral(id(p.text, j)) == neutral(id(top.text, j)))
          j += 3;
        if (j == p.text.size())
          continue;
      }
      if (top.text.size() >= 18 && p.text.size() < top.text.size() &&
          top.score - p.score >= 500 &&
          segment(top.text) <= segment(p.text) + 300)
        continue;
      // A one-key character can be either insertion noise or a modifier.
      // Two common pairs alone are weak evidence. Check the three-character
      // contexts that would be broken by removing this exact key.
      if (p.text.size() + 3 == top.text.size()) {
        const auto &word = top.text;
        size_t j = 0;
        while (j < p.text.size() && !p.text.compare(j, 3, word, j, 3))
          j += 3;
        if (!p.text.compare(j, string::npos, word, j + 3, string::npos)) {
          int support = 0;
          for (size_t start = j > 6 ? j - 6 : 0;
               start <= j && start + 9 <= word.size(); start += 3) {
            auto a = id(word, start), b = id(word, start + 3),
                 c = id(word, start + 6);
            if (spoken(a, b, c) || weight(a, b, c))
              ++support;
          }
          if (support >= 2 ||
              (j == 3 && id(word, 0) == id(word, 3) &&
               spoken(id(word, 0), id(word, 3)) && top.score > p.score + 100))
            continue;
        }
      }
    }
    // When a short phrase has two damaged keys, keep an otherwise
    // well-connected reading over a weaker, equally damaged competitor.
    if (i && top.errors >= 2 && top.text.size() <= 15 &&
        top.text.size() == p.text.size() && p.errors >= top.errors &&
        top.score - p.score > 300) {
      bool connected = true;
      for (size_t j = 3; j < top.text.size(); j += 3)
        if (weight(id(top.text, j - 3), id(top.text, j)) < 200)
          connected = false;
      if (connected && segment(top.text) < segment(p.text))
        continue;
    }
    if (i && removesSpan(paths.front().text, p.text))
      continue;
    auto x = sentenceEvidence(s, p, min(i, size_t(4)), cache);
    double score = 0;
    for (size_t j = 0; j < x.size(); ++j)
      score += x[j] * sentenceWeights[j];
    if (!i)
      reference = x;
    if (paths.front().text.size() <= 39)
      score += contrastScore(x, reference);
    if (top.errors)
      score += motorEvidence(s, p.text);
    if (!i)
      threshold = score + 1.;
    else if (score > threshold) {
      threshold = score;
      best = i;
    }
  }
  if (best)
    rotate(paths.begin(), paths.begin() + best, paths.begin() + best + 1);
}
