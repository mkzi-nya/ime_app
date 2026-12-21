#include "context_features.h"
#include "phone_weights.h"

struct Guess {
  Id c = 0;
  double gain = 0, lead = 0;
};
// A candidate split may leave a placeholder of the wrong root width.
// Score it only if it really accounts for every key of the gap.
static Guess suggest(const vector<Path> &paths, const string &word, int at,
                     int len, vector<pair<double, Id>> *options = nullptr) {
  Id l = id(word, at - 3), r = id(word, at + 3), old = id(word, at);
  const auto &m = windowModel;
  if (len > 5)
    return {};
  auto probs = m.infer(word, at, len);
  if (!windowModel2.data.empty() && windowModel2.chars == m.chars) {
    auto q = windowModel2.infer(word, at, len);
    float a = windowBlendAlpha();
    if (q.size() == probs.size() && a > 0)
      for (size_t i = 0; i < probs.size(); ++i) probs[i] = (1-a)*probs[i] + a*1.5f*q[i];
  }
  if (probs.empty())
    return {};
  auto score = [&](Id c) {
    auto f = localFeatures(word, at, c, probs[m.ids[c]]);
    double value = 0;
    for (int i = 0; i < 18; ++i)
      value += f[i] * phoneWeights[i];
    return value;
  };
  vector<Id> pool;
  auto add = [&](Id c) {
    if (c != old && codeById[c] && codeById[c]->size() == len &&
        find(pool.begin(), pool.end(), c) == pool.end())
      pool.push_back(c);
  };
  for (auto &path : paths) {
    if (path.text.size() == word.size() &&
        !word.compare(0, at, path.text, 0, at) &&
        !word.compare(at + 3, string::npos, path.text, at + 3, string::npos))
      add(id(path.text, at));
  }
  for (auto *side : {&next, &prior}) {
    auto row = side->find(side == &next ? l : r);
    if (row == side->end())
      continue;
    for (auto &item : row->second)
      add(item.second);
  }
  if (cloze) {
    unsigned k = (unsigned(l) << 16) | r;
    auto it = lower_bound(cloze, cloze + completionCount, k,
                          [](auto &a, unsigned b) { return a.key() < b; });
    for (; it != cloze + completionCount && it->key() == k; ++it)
      add(it->word);
  }
  vector<pair<float, Id>> candidates;
  candidates.reserve(m.byLen[len].size());
  for (auto i : m.byLen[len])
    candidates.emplace_back(probs[i], m.chars[i]);
  auto stop = candidates.begin() + min(size_t(10), candidates.size());
  partial_sort(candidates.begin(), stop, candidates.end(), greater<>());
  for (auto it = candidates.begin(); it != stop; ++it)
    add(it->second);
  bool aligned = codeById[old] && codeById[old]->size() == len;
  double initial = aligned ? score(old) : -1e9, best = initial, second = -1e9;
  Id chosen = aligned ? old : 0;
  if (options && aligned)
    options->push_back({initial, old});
  for (auto c : pool) {
    auto v = score(c);
    if (options)
      options->push_back({v, c});
    if (v > best) {
      second = best;
      best = v;
      chosen = c;
    } else
      second = max(second, v);
  }
  if (options) {
    auto stop = options->begin() + min(size_t(5), options->size());
    partial_sort(options->begin(), stop, options->end(), greater<>());
    options->erase(stop, options->end());
    for (auto &item : *options)
      item.first = best - item.first;
  }
  return {chosen, best - initial, best - second};
}
// Use an eight-character window only when both sides of a damaged
// interior root match the input exactly. Keep the original when the
// best replacement has weak support or a close runner-up.
static void phoneContext(const string &s, vector<Path> &paths) {
  if (windowModel.data.empty() || !dialog || !costs || weights.empty() ||
      paths.size() < 2 || paths.front().errors < 2 ||
      paths.front().text.size() < 12 || paths.front().text.size() % 3 ||
      personal.count(s) || paths.front().slip == repeatedSlip)
    return;
  auto &p = paths.front();
  auto &word = p.text;
  int at = -1, len = 0, off = 0;
  for (int j = 0; j < int(word.size()); j += 3) {
    auto code = codeById[id(word, j)];
    if (!code || off + code->size() > s.size())
      return;
    int bad = 0;
    for (char c : *code)
      bad += s[off++] != c;
    if (!bad)
      continue;
    if (!j || j + 3 == word.size() || at >= 0 || bad < 2)
      return;
    at = j;
    len = code->size();
  }
  if (at < 0 || off != s.size() || evidence(s, word) == 850)
    return;
  auto [chosen, gain, lead] = suggest(paths, word, at, len);
  if (!chosen || chosen == id(word, at) || gain < 0.25)
    return;
  string alt = word;
  alt.replace(at, 3, text.at(chosen));
  auto it = find_if(paths.begin(), paths.end(),
                    [&](auto &x) { return x.text == alt; });
  bool promote = gain > 0.75 && lead > 0.25;
  // Preserve longer, independently attested words when changing one
  // character would destroy the whole lexical match.
  if (promote) {
    for (int i = max(0, at - 12); i <= at && promote; i += 3) {
      uint32_t h = 2166136261u, h2 = h;
      for (int j = i; j < min(i + 15, int(word.size())); ++j) {
        h = (h ^ (unsigned char)word[j]) * 16777619u;
        h2 = (h2 ^ (unsigned char)alt[j]) * 16777619u;
        if (j >= at + 2 && j - i >= 8 && (j + 1) % 3 == 0 &&
            lookup(h, word.data() + i, j - i + 1) < 1000000 &&
            lookup(h2, alt.data() + i, j - i + 1) == 1000000)
          promote = false;
      }
    }
  }
  if (it == paths.end()) {
    int base = p.score;
    paths.insert(paths.begin() + (promote ? 0 : 1), {base - 120, 2, alt, true});
  } else
    rotate(paths.begin() + (promote ? 0 : 1), it, it + 1);
}

// Score at most six distinct gaps. Prefer literal boundaries before
// trying a nearby slip or merging a spurious short root into the gap.
static void alternatives(const string &s, vector<Path> &paths,
                         vector<pair<double, string>> &reserve) {
  if (windowModel.data.empty() || paths.size() < 2 ||
      paths[0].text.size() < 15 || !dialog || !costs || weights.empty() ||
      personal.count(s))
    return;
  vector<Flanks> gaps;
  vector<tuple<string, int, int>> seen;
  vector<string> proposals;
  for (int i = 0; i < min(12, int(paths.size())); ++i) {
    const auto &w = paths[i].text;
    if (w.size() % 3 || w.size() < 15 || w.size() > 90)
      continue;
    bool valid = true;
    for (size_t j = 0; j < w.size(); j += 3)
      if (!id(w, j)) {
        valid = false;
        break;
      }
    if (!valid)
      continue;
    auto gap = matchFlanks(s, w, 1);
    if (!gap.phrase.empty())
      gaps.push_back(std::move(gap));
    else if (paths[0].errors >= 2) {
      auto [at, len] = slipGap(s, w);
      if (len)
        gaps.push_back({w, at, len});
    }
  }
  // A stray key may have decoded as a real character. Expand just once,
  // retaining the original hypothesis and both sides of the context.
  size_t n = gaps.size();
  for (size_t i = 0; i < n; ++i) {
    auto [phrase, at, len] = gaps[i];
    for (int delta : {-3, 3}) {
      int j = at + delta;
      if (j < 3 || j + 3 >= phrase.size())
        continue;
      auto code = codeById[id(phrase, j)];
      if (!code || code->size() + len > 5)
        continue;
      auto shortPhrase = phrase;
      shortPhrase.erase(j, 3);
      gaps.push_back({shortPhrase, min(j, at), len + int(code->size())});
    }
  }
  for (auto &gap : gaps) {
    auto [trial, at, len] = std::move(gap);
    if (len < 2)
      continue;
    if (trial.empty() || trial.size() < 15)
      continue;
    string masked = trial;
    masked.erase(at, 3);
    auto key = make_tuple(masked, at, len);
    if (find(seen.begin(), seen.end(), key) != seen.end())
      continue;
    if (seen.size() >= 6)
      break;
    seen.push_back(key);
    vector<pair<double, Id>> options;
    auto g = suggest(paths, trial, at, len, &options);
    for (auto [margin, letter] : options) {
      if (margin > 4.0)
        break;
      if (letter == g.c && g.lead >= .25)
        continue;
      string word = trial;
      word.replace(at, 3, text.at(letter));
      if (!removesSpan(paths[0].text, word))
        reserve.emplace_back(margin + .45 * (seen.size() - 1), std::move(word));
    }
    if (!g.c || g.lead < .25)
      continue;
    trial.replace(at, 3, text.at(g.c));
    if (removesSpan(paths[0].text, trial))
      continue;
    if (any_of(paths.begin(), paths.end(),
               [&word = trial](auto &p) { return p.text == word; }))
      continue;
    if (find(proposals.begin(), proposals.end(), trial) == proposals.end())
      proposals.push_back(std::move(trial));
  }
  int i = 3;
  for (auto &word : proposals) {
    int base = paths[0].score;
    paths.insert(paths.begin() + min(i, int(paths.size())),
                 {base - 260, 2, word, true});
    i += 2;
  }
}
static void extend(vector<Path> &paths, vector<pair<double, string>> &reserve) {
  sort(reserve.begin(), reserve.end());
  if (paths.empty() || reserve.empty())
    return;
  size_t slot = 9;
  for (auto &[margin, word] : reserve) {
    if (slot > 13)
      break;
    if (any_of(paths.begin(), paths.end(),
               [&candidate = word](const Path &path) {
                 return candidate == path.text;
               }))
      continue;
    paths.insert(paths.begin() + min(slot, paths.size()),
                 {paths[0].score - 300 - int(75 * margin), 2, word, true});
    slot += 2;
  }
}
