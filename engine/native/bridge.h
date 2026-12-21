// Reconsider a short ambiguous span only between two literal anchors.
namespace bridge {
using Id = uint16_t;
static vector<vector<uint64_t>> weights;
static unordered_map<Id, vector<pair<int, Id>>> next, prior;
static unordered_map<Id, string> text;
struct Completion {
  Id left, right, word, count;
  unsigned key() const { return (unsigned(left) << 16) | right; }
};
static_assert(sizeof(Completion) == 8);
static const Completion *cloze;
static size_t completionCount;
static Id id(string_view w, size_t i) {
  auto p = (const unsigned char *)w.data() + i;
  if ((p[0] & 240) != 224 || (p[1] & 192) != 128 || (p[2] & 192) != 128)
    return 0;
  return ((p[0] & 15) << 12) | ((p[1] & 63) << 6) | (p[2] & 63);
}
static uint64_t key(Id a, Id b, Id c = 0) {
  return (uint64_t(a) << 32) | (uint64_t(b) << 16) | c;
}
static int weight(Id a, Id b, Id c = 0) {
  const auto &row = weights[a];
  auto k = key(b, c);
  auto it = lower_bound(row.begin(), row.end(), k);
  return it != row.end() && (*it >> 16) == (k >> 16) ? int(*it & 65535) : 0;
}
static unordered_map<string, habits::Character> roots;
// The root dictionary is immutable after load. Avoid a hash and string
// construction for every character in every complete reading.
static const string *codeById[65536];
static const unsigned char *costs;
static uint32_t mask;
static int lookup(uint32_t h, const char *p, int n) {
  for (unsigned probe = 0; probe < 128; ++probe) {
    auto slot = costs + 18 * ((h + probe) & mask);
    if (!slot[0])
      break;
    if (slot[0] == n && !memcmp(slot + 1, p, n)) {
      int16_t value;
      memcpy(&value, slot + 16, 2);
      return value;
    }
  }
  return 1000000;
}
// Score a complete reading with the cheapest segmentation, independent of
// how the first pass split the mistyped roots.
static int segment(const string &s) {
  if (!costs || s.size() % 3)
    return 0;
  vector<int> best(s.size() / 3 + 1, 1000000);
  best[0] = 0;
  for (size_t i = 0; i < s.size(); i += 3) {
    uint32_t hash = 2166136261u;
    for (size_t j = i; j < min(i + 15, s.size()); ++j) {
      hash = (hash ^ (unsigned char)s[j]) * 16777619u;
      if ((j + 1) % 3)
        continue;
      int cost = lookup(hash, s.data() + i, j + 1 - i);
      if (j == i + 2)
        cost = min(cost, 1600);
      best[(j + 1) / 3] = min(best[(j + 1) / 3], best[i / 3] + cost);
    }
  }
  return best.back();
}
// Immutable, memory-mapped corpus counts. Check all three characters
// on every hit, including the zero sentinel for a two-character lookup.
static const uint64_t *dialog;
static int spoken(Id a, Id b, Id c = 0) {
  if (!dialog || !a || !b)
    return 0;
  uint64_t k = (uint64_t(a) << 32) | (uint64_t(b) << 16) | c;
  unsigned slot = (k * 11400714819323198485ULL) >> 45;
  for (unsigned i = 0; i < 64; ++i) {
    auto value = dialog[(slot + i) & 524287];
    if (!value)
      break;
    if ((value >> 16) == k)
      return value & 65535;
  }
  return 0;
}
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8)
#include "window_model.h"
#endif
static void load(const string &file) {
  const auto base = file.substr(0, file.find_last_of('/') + 1);
  ifstream in(base + "cjtw.grams", ios::binary);
  ifstream dict(base + "cjtw.roots");
  if (!in || !dict)
    return;
  int fd = open((base + "cjtw.cost").c_str(), O_RDONLY);
  if (fd < 0)
    return;
  struct stat st;
  if (fstat(fd, &st) || st.st_size < 18 || st.st_size % 18 ||
      st.st_size > (1LL << 30)) {
    close(fd);
    return;
  }
  auto mapped = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (mapped == MAP_FAILED)
    return;
  costs = static_cast<const unsigned char *>(mapped);
  mask = st.st_size / 18 - 1;
  int corpus = open((base + "cjtw.dialog").c_str(), O_RDONLY);
  if (corpus >= 0) {
    if (!fstat(corpus, &st) && st.st_size == 4194304) {
      auto map = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, corpus, 0);
      if (map != MAP_FAILED)
        dialog = static_cast<const uint64_t *>(map);
    }
    close(corpus);
  }
  roots = habits::chars;
  string word, code;
  while (dict >> word >> code)
    if (word.size() == 3)
      roots.emplace(word, habits::Character{code, ""});
  for (auto &entry : roots) {
    if (entry.first.size() != 3)
      continue;
    Id c = id(entry.first, 0);
    if (!c)
      continue;
    text[c] = entry.first;
    codeById[c] = &entry.second.code;
  }
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8)
  windowModel.load(base + "cjtw.window");
#endif
  int masked = open((base + "cjtw.cloze").c_str(), O_RDONLY);
  if (masked >= 0) {
    if (!fstat(masked, &st) && st.st_size > 0 && st.st_size % 8 == 0 &&
        st.st_size < 64 * 1024 * 1024) {
      auto map = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, masked, 0);
      if (map != MAP_FAILED) {
        cloze = static_cast<const Completion *>(map);
        completionCount = st.st_size / 8;
      }
    }
    close(masked);
  }
  weights.resize(65536);
  uint32_t header[2];
  while (in.read((char *)header, 8) && header[1]) {
    if (header[0] >= 65536 || header[1] > 1000000) {
      weights.clear();
      return;
    }
    auto &row = weights[header[0]];
    row.resize(header[1]);
    if (!in.read((char *)row.data(), row.size() * 8)) {
      weights.clear();
      return;
    }
  }
  Id r[4];
  while (in.read((char *)r, 8)) {
    auto [dir, a, w, b] = r;
    if (text.count(b))
      (dir ? prior : next)[a].emplace_back(w, b);
  }
}
static int fluency(const vector<Id> &v) {
  int score = 0;
  for (size_t i = 1; i < v.size(); i++) {
    score += weight(v[i - 1], v[i]) - 300;
    if (i > 1)
      score += weight(v[i - 2], v[i - 1], v[i]) / 2;
  }
  return score;
}
// Two isolated substitutions preserve the position of every other root.
constexpr int twoSlips = 215;
static int evidence(const string &, const string &);
static void repair(const string &s, vector<Path> &paths) {
  if (weights.empty() || paths.empty() || s.size() < 10 || personal.count(s))
    return;
  // A literal parse can contain stray one-root characters or an isolated
  // character with no evidence on either side. Otherwise preserve first place.
  bool fragmented = false;
  auto &top = paths.front();
  if (!top.errors) {
    int run = 0;
    for (size_t i = 0; i + 3 <= top.text.size(); i += 3) {
      auto it = roots.find(top.text.substr(i, 3));
      run = it != roots.end() && it->second.code.size() == 1 ? run + 1 : 0;
      if (run >= 2 || (i >= 3 && i + 6 <= top.text.size() &&
                       !weight(id(top.text, i - 3), id(top.text, i)) &&
                       !weight(id(top.text, i), id(top.text, i + 3)))) {
        fragmented = true;
        break;
      }
    }
  }
  int originalFit = evidence(s, top.text);
  int topCost = segment(top.text);
  vector<Path> extra;
  for (int p = 0; p < min(9, (int)paths.size()); p++) {
    const auto &path = paths[p];

    int n = path.text.size() / 3;
    if (n < 3 || path.text.size() != 3 * n)
      continue;
    vector<Id> v;
    vector<int> l(n + 1, -1), r(n + 1, -1);
    for (int i = 0; i < n; i++)
      v.push_back(id(path.text, i * 3));
    if (find(v.begin(), v.end(), 0) != v.end())
      continue;
    l[0] = 0;
    r[n] = s.size();
    for (int i = 0; i < n; i++) {
      auto it = roots.find(path.text.substr(i * 3, 3));
      if (it == roots.end() ||
          s.compare(l[i], it->second.code.size(), it->second.code))
        break;
      l[i + 1] = l[i] + it->second.code.size();
    }
    for (int i = n - 1; i >= 0; i--) {
      auto it = roots.find(path.text.substr(i * 3, 3));
      if (it == roots.end())
        break;
      int at = r[i + 1] - int(it->second.code.size());
      if (at < 0 || s.compare(at, it->second.code.size(), it->second.code))
        break;
      r[i] = at;
    }
    int base = fluency(v);
    for (int i = 1; i < n - 1 && l[i] >= 0; i++)
      for (int j = i + 1; j < n && j <= i + 4; j++) {
        int gap = r[j] - l[i];
        if (!path.errors && j == i + 1)
          continue;
        if (gap < 2 || gap > 5 || s.size() - gap < 8)
          continue;
        if (j > i + 1) {
          int substantial = 0;
          for (int t = i; t < j; t++)
            substantial +=
                !text.count(v[t]) || roots.at(text.at(v[t])).code.size() > 1;
          if (substantial > 1 || (!path.errors && substantial))
            continue;
        }
        auto a = v[i - 1], b = v[j];
        auto left = next.find(a), right = prior.find(b);
        unsigned maskKey = (unsigned(a) << 16) | b;
        const Completion *both = nullptr;
        size_t matches = 0;
        if (cloze && path.errors) {
          both = lower_bound(
              cloze, cloze + completionCount, maskKey,
              [](const Completion &row, unsigned k) { return row.key() < k; });
          while (matches < 12 && both + matches < cloze + completionCount &&
                 both[matches].key() == maskKey)
            ++matches;
        }
        for (int source = 0; source < 3; ++source) {
          if ((source == 0 && left == next.end()) ||
              (source == 1 && right == prior.end()))
            continue;
          auto choices = source == 0   ? &left->second
                         : source == 1 ? &right->second
                                       : nullptr;
          size_t total = choices ? choices->size() : matches;
          for (size_t h = 0; h < total; ++h) {
            Id c = choices ? (*choices)[h].second : both[h].word;
            if (!codeById[c])
              continue;
            const auto &root = *codeById[c];
            if (root.size() != gap || (j == i + 1 && v[i] == c))
              continue;
            int support = weight(a, c) + weight(c, b) + weight(a, c, b) +
                          (originalFit != 340
                               ? spoken(a, c) + spoken(c, b) + spoken(a, c, b)
                               : 0);
            if (source == 2)
              support += 500;
            if (support < 510 || c == a || c == b)
              continue;
            vector<Id> changed = v;
            changed[i] = c;
            changed.erase(changed.begin() + i + 1, changed.begin() + j);
            int gain = fluency(changed) - base;
            if (originalFit != 340 && path.errors && j == i + 1) {
              auto local = [&](Id x) {
                return spoken(a, x) + spoken(x, b) + spoken(a, x, b) +
                       (i > 1 ? spoken(v[i - 2], a, x) : 0) +
                       (j + 1 < n ? spoken(x, b, v[j + 1]) : 0);
              };
              gain += local(c) - local(v[i]);
            }
            int cost = 620 + (j == i + 1 ? 200 : 0);
            for (int k = 0; k < gap; k++)
              if (root[k] == s[l[i] + k])
                cost -= 90;
            if (source == 2)
              gain += min(850, 350 + 30 * both[h].count);
            if (gain < 100)
              continue;
            auto word = path.text.substr(0, 3 * i) + text.at(c) +
                        path.text.substr(3 * j);
            int improvement = topCost - segment(word);
            // Never use an alternate split to turn one cleanly encoded
            // character into a different one purely by word frequency.
            bool protect = !top.errors && word.size() >= top.text.size() &&
                           improvement < 500;
            int delta = (gain - cost) / 3 + (improvement - 450) / 2;
            if (delta < -450)
              continue;
            int score =
                top.score + min(400, delta) - (top.score - path.score) / 4;
            if (protect || originalFit == 850)
              score = min(score, top.score - 1);
            extra.push_back({score, 2, word, true});
          }
        }
      }
  }
  if (extra.empty())
    return;
  // Keep the existing ordering of exact and previously restored readings.
  if ((!top.errors && !fragmented) || top.text.size() <= 15 || top.restored)
    for (auto &candidate : extra)
      candidate.score = min(candidate.score, top.score - 1);
  stable_sort(extra.begin(), extra.end(),
              [](auto &a, auto &b) { return a.score > b.score; });

  set<string> added;
  extra.erase(remove_if(extra.begin(), extra.end(),
                        [&](auto &p) { return !added.insert(p.text).second; }),
              extra.end());
  if (extra.size() > 5)
    extra.resize(5);
  for (auto &candidate : extra) {
    auto pos = find_if(paths.begin(), paths.end(), [&](auto &path) {
      return path.score < candidate.score;
    });
    paths.insert(pos, candidate);
  }
  set<string> seen;
  paths.erase(remove_if(paths.begin(), paths.end(),
                        [&](auto &p) { return !seen.insert(p.text).second; }),
              paths.end());
  if (paths.size() > 48)
    paths.resize(48);
}
// Score only the new word boundary. Internal pairs already contribute
// to the dictionary frequency. Bound each contribution so that common
// collocations cannot pay for arbitrary missing roots.
static int joinScore(const string &left, string_view right) {
  if (weights.empty() || left.empty() || left.size() % 3 || right.empty() ||
      right.size() % 3)
    return 0;
  auto a = id(left, left.size() - 3), b = id(right, 0);
  if (!a || !b)
    return 0;
  int pair = weight(a, b);
  int tri = left.size() >= 6 ? weight(id(left, left.size() - 6), a, b) : 0;
  if (right.size() >= 6)
    tri = max(tri, weight(a, b, id(right, 3)));
  return min(155, pair / 6 + tri / 5);
}

// Check the complete root stream across segmentation boundaries.
// A swap spanning two words is one slip, even if the trie saw two.
static int evidence(const string &s, const string &word) {
  if (word.size() % 3)
    return 0;
  string k;
  k.reserve(s.size() + 1);
  for (size_t i = 0; i < word.size(); i += 3) {
    auto code = codeById[id(word, i)];
    if (!code)
      return 0;
    k += *code;
    if (k.size() > s.size() + 1)
      return 0;
  }
  size_t i = 0;
  while (i < min(s.size(), k.size()) && s[i] == k[i])
    ++i;
  if (k.size() == s.size()) {
    if (i == s.size())
      return 1200;
    if (i + 1 < s.size() && s[i] == k[i + 1] && s[i + 1] == k[i] &&
        !s.compare(i + 2, string::npos, k, i + 2, string::npos))
      return 850;
    if (!s.compare(i + 1, string::npos, k, i + 1, string::npos))
      return penalty[int(s[i])][int(k[i])] <= 490 ? 260 : 60;
    size_t j = i + 1;
    while (j < s.size() && s[j] == k[j])
      ++j;
    if (s.size() >= 13 && j >= i + 3 && j < s.size() &&
        !s.compare(j + 1, string::npos, k, j + 1, string::npos))
      return twoSlips;
  }
  if (k.size() == s.size() + 1 &&
      !s.compare(i, string::npos, k, i + 1, string::npos))
    return 340;
  if (s.size() == k.size() + 1 &&
      !s.compare(i + 1, string::npos, k, i, string::npos))
    return 290;
  return 0;
}
#include "ranking.h"
#ifndef COLLECT
#include "rank_weights.h"
#endif
// Collapsing a fragmented character may shorten the reading. Reject
// alternatives which simply remove an intact substring of the first path.
static bool removesSpan(const string &before, const string &after) {
  if (after.size() >= before.size())
    return false;
  size_t left = 0;
  while (left < after.size() && !before.compare(left, 3, after, left, 3))
    left += 3;
  auto root = codeById[id(before, left)];
  if (before.size() - after.size() == 3 && root && root->size() == 1)
    return false;
  return !before.compare(left + before.size() - after.size(), string::npos,
                         after, left, string::npos);
}
static pair<int, int> slipGap(const string &s, const string &phrase) {
  int target = -1, width = 0, slips = 0;
  size_t off = 0;
  for (int i = 0; i < int(phrase.size()); i += 3) {
    auto code = codeById[id(phrase, i)];
    if (!code || off + code->size() > s.size())
      return {};
    int bad = 0, near = 0;
    for (char c : *code) {
      char k = s[off++];
      if (k != c) {
        ++bad;
        near += penalty[int(k)][int(c)] <= 490;
      }
    }
    if (!bad)
      continue;
    if (bad == 1) {
      if (!near || ++slips > 1)
        return {};
    } else {
      if (target >= 0 || !i || i + 3 == phrase.size())
        return {};
      width = code->size();
      target = i;
    }
  }
  if (off != s.size() || target < 0 || slips != 1)
    return {};
  return {target, width};
}
#if (defined(__APPLE__) && defined(CJ_MLM)) || defined(CJ_Q8)
#include "context_features.h"
#include "context_weights.h"
static float localScore(const string &s, int at, Id c, float prob) {
  auto x = localFeatures(s, at, c, prob);
  double result = 0;
  for (size_t i = 0; i < x.size(); ++i)
    result += x[i] * localWeights[i];
  return result;
}
// Only reconsider ambiguous multi-character segmentations. Score the edited
// span and its immediate neighbors on both sides, normalized by span length.
template <class Encode>
static bool confirmsBoundary(const string &before, const string &after,
                             const Encode &encode) {
  using namespace masked;
  size_t l = 0, r = 0, limit = min(before.size(), after.size());
  while (l < limit && !before.compare(l, 3, after, l, 3))
    l += 3;
  while (l + r < limit && !before.compare(before.size() - r - 3, 3, after,
                                          after.size() - r - 3, 3))
    r += 3;
  if (!l || !r || l + r == limit ||
      max(before.size(), after.size()) - l - r > 9)
    return false;
  vector<Query> batch;
  auto append = [&](const string &word) {
    auto ids = encode(word);
    for (size_t i = l - 3; i <= word.size() - r; i += 3) {
      if (ids[i / 3 + 1] <= 100)
        return false;
      batch.push_back({ids, int(i / 3 + 1)});
    }
    return true;
  };
  if (!append(before))
    return false;
  size_t middle = batch.size();
  if (!append(after) ||
      batch.size() * (max(before.size(), after.size()) / 3 + 3) > 144)
    return false;
  auto scores = infer(batch);
  if (scores.empty())
    return false;
  auto lp = [&](size_t i) {
    return scores[i * V + batch[i].ids[batch[i].mask]];
  };
  auto mean = [&](size_t i, size_t end) {
    float sum = 0;
    for (size_t j = i; j < end; ++j)
      sum += lp(j);
    return sum / (end - i);
  };
  float gain = mean(middle, batch.size()) - mean(0, middle);
  float left = lp(middle) - lp(0);
  float right = lp(batch.size() - 1) - lp(middle - 1);
  return gain > 1.75f && min(left, right) > -1.5f && left + right > 1.5f;
}
struct Gap {
  int row = -1, at = 0, width = 0;
  bool split = false;
};

static Gap queueGap(vector<int> probe, int first, int width, bool split,
                    vector<masked::Query> &queries) {
  int mask = first / 3 + 1;
  size_t longest = probe.size();
  for (int i = 0; i < int(queries.size()); ++i) {
    auto &q = queries[i];
    longest = max(longest, q.ids.size());
    if (q.mask == mask && q.ids == probe)
      return {i, first, width, split};
  }
  if ((queries.size() + 1) * longest > 180)
    return {};
  queries.push_back({std::move(probe), mask});
  return {int(queries.size()) - 1, first, width, split};
}
// Permit one neighboring-key slip elsewhere in the sentence when
// the remaining damage is confined to one interior root.
static Gap locateWithSlip(const string &s, const string &phrase,
                          const vector<int> &ids,
                          vector<masked::Query> &queries) {
  auto gap = slipGap(s, phrase);
  int target = gap.first, width = gap.second;
  if (!width)
    return {};
  return queueGap(ids, target, width, false, queries);
}
// All mismatches must lie inside one root or two adjacent fragments.
// Never consume a correctly typed neighboring character to make a gap.
static Gap locateGap(const string &s, const string &phrase,
                     const vector<int> &original,
                     vector<masked::Query> &queries) {
  if (phrase.size() < 12)
    return {};
  int first = -1, last = -1, wrong = 0, width = 0;
  size_t off = 0;
  for (int i = 0; i < int(phrase.size()); i += 3) {
    auto root = codeById[id(phrase, i)];
    if (!root || off + root->size() > s.size())
      return {};
    int diff = 0;
    for (char c : *root)
      diff += s[off++] != c;
    if (!diff)
      continue;
    if (!i || i + 3 == phrase.size())
      return {};
    if (first < 0)
      first = i;
    if (i - first > 3)
      return {};
    last = i;
    wrong += diff;
    width += root->size();
  }
  if (off != s.size() || wrong < 2 || width > 5)
    return {};
  bool split = last != first;
  int mask = first / 3 + 1;
  auto probe = original;
  if (split) {
    auto x = id(phrase, first), y = id(phrase, last);
    if (phrase.size() < 21 || weight(x, y) + spoken(x, y) >= 450)
      return {};
    probe.erase(probe.begin() + mask + 1);
  }
  return queueGap(std::move(probe), first, width, split, queries);
}

#endif
// A broken root may have been decoded into multiple characters. Align the
// suffix independently of the prefix so those characters need not account
// for the right number of keys. The placeholder at 'at' will be masked.
struct Flanks {
  string phrase;
  int at, width;
};
static Flanks matchFlanks(const string &s, const string &word, size_t minWidth = 2) {
  size_t l = 0, r = word.size(), start = 0, end = s.size();
  while (l < r) {
    auto code = codeById[id(word, l)];
    if (!code || s.compare(start, code->size(), *code))
      break;
    start += code->size();
    l += 3;
  }
  while (r > l) {
    auto code = codeById[id(word, r - 3)];
    if (!code || code->size() > end - start ||
        s.compare(end - code->size(), code->size(), *code))
      break;
    end -= code->size();
    r -= 3;
  }
  if (!l || r == word.size() || r == l || r - l > 9 || end - start < minWidth ||
      end - start > 5)
    return {};
  return {word.substr(0, l + 3) + word.substr(r), int(l), int(end - start)};
}
static void reorder(vector<Path> &paths, const string &s) {
  if (paths.size() < 2 || weights.empty() || !costs ||
      paths.front().text.size() < 12)
    return;
  struct Item {
    int rank;
    size_t index;
  };
  vector<Item> order;
  vector<int> fit(paths.size());
#if (defined(__APPLE__) && defined(CJ_MLM)) || defined(CJ_Q8)
#ifdef CJ_LARGE
#include "large_weights.h"
#else
#include "semantic_weights.h"
#endif
  vector<array<double, 40>> inputs(paths.size());
#endif
  int length = paths.front().text.size() / 3;
  const auto &first = paths.front();
  // On short phrases, keep the lexicon's reconstructed reading when
  // the input also changed length. Long sentence weights assume alignment.
  const bool useModel = dialog && length >= 4 &&
                        !(length == 4 && paths.front().restored &&
                          !evidence(s, paths.front().text));
  for (size_t pos = 0; pos < paths.size(); ++pos) {
    auto &p = paths[pos];
    // Back off sparse pronoun spellings for grammar only. The candidate
    // and the key evidence keep their original spelling.
    string reading = p.text;
    vector<Id> v;
    for (size_t i = 0; i + 3 <= reading.size(); i += 3) {
      auto c = id(reading, i);
      if (c == u'妳' || c == u'祢')
        reading.replace(i, 3, "你");
      if (c == u'牠' || c == u'祂')
        reading.replace(i, 3, "他");
      v.push_back(id(reading, i));
    }
    if (p.text.size() % 3 || find(v.begin(), v.end(), 0) != v.end())
      return;
    // Combine the best word boundaries with short-range character evidence.
    // A lower word cost alone favours deleting words, so cap its length bonus.
    int cost = segment(reading);
    int coherence = fluency(v) / 5 - cost / 3;
    for (size_t i = 1; i < v.size(); ++i) {
      coherence += spoken(v[i - 1], v[i]) - 90;
      if (i >= 2)
        coherence += spoken(v[i - 2], v[i - 1], v[i]);
    }
    int diff = int(v.size()) - length;
    coherence += min(0, diff) * 180;
    for (size_t i = 1; i < v.size(); i++) {
      auto a = p.text.substr(3 * i - 3, 3), b = p.text.substr(3 * i, 3);
      if (!weight(v[i - 1], v[i]) && a == b)
        coherence -= 180;
      if ((a == "的" || a == "地") &&
          (b == "的" || b == "了" || b == "著" || b == "過"))
        coherence -= 500;
      if (i + 1 < v.size() && !weight(v[i - 1], v[i]) &&
          !weight(v[i], v[i + 1]))
        coherence -= 520;
    }
    fit[pos] = evidence(s, p.text);
#if defined(COLLECT) || defined(DUMP_FEATURES)
    auto datum = features(s, p, pos, fit[pos], v, cost, coherence);
    cerr << s << " " << p.text;
    for (auto x : datum)
      cerr << " " << x;
    cerr << "\n";
#endif
    int bonus = fit[pos] == 340 ? 140 : fit[pos] == twoSlips ? 260 : 0;
    int rank = p.score + coherence + fit[pos] + bonus;
    // Pairwise local rerank. A path is penalized only when another path
    // covers the identical root span with fewer dictionary terms.
    for (const auto &other : paths) {
      if (&other == &p || other.errors > p.errors) continue;
      bool dominated = false;
      for (size_t i = 0; i < p.spans.size() && !dominated; ++i) {
        int chars = 0;
        for (size_t j = i; j < p.spans.size(); ++j) {
          chars += p.spans[j].chars;
          if (j == i || chars < 2) continue;
          auto start = p.spans[i].rootStart, end = p.spans[j].rootEnd;
          for (size_t k = 0; k < other.spans.size(); ++k) {
            if (other.spans[k].rootStart > start) break;
            for (size_t l = k; l < other.spans.size(); ++l) {
              if (other.spans[l].rootEnd > end) break;
              if (other.spans[k].rootStart == start &&
                  other.spans[l].rootEnd == end &&
                  l - k + 1 < j - i + 1) dominated = true;
            }
          }
        }
      }
      if (dominated) { rank -= 560; break; }
    }
#ifndef COLLECT
    if (useModel) {
      auto f = features(s, p, pos, fit[pos], v, cost, coherence);
#if (defined(__APPLE__) && defined(CJ_MLM)) || defined(CJ_Q8)
      inputs[pos] = f;
#endif
      double learned = 0;
      for (size_t j = 0; j < f.size(); ++j)
        learned += f[j] * coefficients[j];
      rank = rank / 4 + int(learned * 240);
    }
#endif
    order.push_back({rank, pos});
  }
  stable_sort(order.begin(), order.end(),
              [](auto &a, auto &b) { return a.rank > b.rank; });
  size_t winner = 0;
  // Score all complete paths on the same scale. For clean input require
  // a clear margin before preferring a repair. A remembered choice and
  // consistent keyboard offset are stronger evidence than corpus frequency.
  if (!personal.count(s) && first.slip != repeatedSlip && fit[0] != 850) {
    int baseline = find_if(order.begin(), order.end(), [](const auto &x) {
                     return x.index == 0;
                   })->rank;
    bool model = useModel;
    int margin = first.errors ? (model ? 25 : 145) : 180;
    for (auto &item : order) {
      if (item.rank < baseline + margin)
        break;
      auto &alt = paths[item.index];
      if (removesSpan(first.text, alt.text))
        continue;
      if (!model &&
          (!first.errors || alt.text.size() != first.text.size() ||
           alt.errors > first.errors || alt.score < first.score - 380))
        continue;
      if (!first.errors && (s.size() < 15 || alt.score < first.score - 1100))
        continue;
      if (alt.text.size() + 6 < first.text.size() ||
          alt.text.size() > first.text.size() + 6)
        continue;
      winner = item.index;
      break;
    }
  }
#if (defined(__APPLE__) && defined(CJ_MLM)) || defined(CJ_Q8)
  if (useModel && masked::modelLoaded() && !personal.count(s) &&
      first.slip != repeatedSlip && fit[0] != 850 &&
      paths[winner].text.size() <= 90) {
    using namespace masked;
    vector<Query> queries;
    struct Term {
      int row, token, sign;
    };
    struct Comparison {
      size_t index;
      vector<Term> terms;
    };
    vector<Comparison> comparisons;
    auto encode = [](const string &word) {
      vector<int> x{101};
      for (size_t i = 0; i < word.size(); i += 3)
        x.push_back(tokens[id(word, i)]);
#ifdef CJ_LARGE
      x.push_back(511);
#endif
      x.push_back(102);
      return x;
    };
    auto baseIndex = winner;
    auto original = encode(paths[baseIndex].text);
    for (auto &item : order) {
      if (item.rank < order[0].rank - 1400 || comparisons.size() >= 5)
        break;
      if (item.index == baseIndex)
        continue;
      auto &alt = paths[item.index];
      if (alt.text.size() > 90 || removesSpan(paths[baseIndex].text, alt.text))
        continue;
      auto other = encode(alt.text);
      if (original == other)
        continue;
      int l = 1, r = 1, limit = min(original.size(), other.size());
      while (l < limit - 1 && original[l] == other[l])
        ++l;
      while (r < limit - l &&
             original[original.size() - 1 - r] == other[other.size() - 1 - r])
        ++r;
      if (original.size() + other.size() - 2 * (l + r) > 9)
        continue;
      Comparison c{item.index, {}};
      auto add = [&](const vector<int> &x, int sign) {
        for (int i = max(1, l - 1);
             i < min(int(x.size()) - 1, int(x.size()) - r + 1); i++) {
          int row = 0;
          for (auto &q : queries) {
            if (q.mask == i && q.ids.size() == x.size() &&
                equal(x.begin(), x.begin() + i, q.ids.begin()) &&
                equal(x.begin() + i + 1, x.end(), q.ids.begin() + i + 1))
              break;
            row++;
          }
          if (row == queries.size())
            queries.push_back({x, i});
          c.terms.push_back({row, x[i], sign});
        }
      };
      size_t previous = queries.size();
      add(original, -1);
      add(other, 1);
      size_t longest = 0;
      for (const auto &q : queries)
        longest = max(longest, q.ids.size());
      if (queries.size() * longest > 180 && !comparisons.empty()) {
        queries.resize(previous);
        // A one-character difference shares a masked position. Retain
        // this comparison without growing the inference batch.
        if (original.size() != other.size() || l + r + 1 != original.size())
          continue;
        auto found = find_if(queries.begin(), queries.end(), [&](auto &q) {
          return q.mask == l && q.ids == original;
        });
        if (found == queries.end())
          continue;
        int reused = found - queries.begin();
        c.terms = {{reused, original[l], -1}, {reused, other[l], 1}};
      }
      comparisons.push_back(std::move(c));
    }

    size_t source = baseIndex;
    auto gap = paths[baseIndex].errors && fit[baseIndex] != 850
                   ? locateGap(s, paths[baseIndex].text, original, queries)
                   : Gap{};
    const bool tryAlternatives = paths[baseIndex].errors >= 2 &&
                                 fit[baseIndex] != 850 &&
                                 fit[baseIndex] != 340 && fit[baseIndex] != 290;
    if (gap.row < 0 && tryAlternatives && paths[baseIndex].errors >= 3)
      gap = locateWithSlip(s, paths[baseIndex].text, original, queries);
    // A lower path can have two clean flanks even if the best reading
    // lost a word boundary. Reuse the existing batch and its token cap.
    if (gap.row < 0 && tryAlternatives) {
      int budget = 6;
      for (const auto &entry : order) {
        if (--budget < 0)
          break;
        auto i = entry.index;
        if (i == baseIndex || !paths[i].errors || fit[i] == 850 ||
            paths[i].text.size() > 90)
          continue;
        auto probe = encode(paths[i].text);
        auto count = queries.size();
        auto trial = locateGap(s, paths[i].text, probe, queries);
        if (trial.row < 0)
          continue;
        if (trial.split) {
          queries.resize(count);
          continue;
        }
        source = i;
        gap = trial;
        break;
      }
    }
    string restored;
    if (gap.row < 0 && tryAlternatives) {
      int budget = 10;
      for (auto &entry : order) {
        if (--budget < 0)
          break;
        auto &word = paths[entry.index].text;
        if (word.size() < 15 || word.size() > 90)
          continue;
        auto [trial, at, width] = matchFlanks(s, word);
        if (trial.empty())
          continue;
        auto g = queueGap(encode(trial), at, width, false, queries);
        if (g.row < 0)
          continue;
        restored = std::move(trial);
        source = entry.index;
        gap = g;
        break;
      }
    }
    const string &phrase = restored.empty() ? paths[source].text : restored;
    const bool secondary = !restored.empty() || source != baseIndex;
    auto [row, at, width, split] = gap;
    // Different segmentations can obscure different roots. Keep up to
    // three distinct contexts in the existing bounded inference batch.
    struct Alternate {
      string phrase;
      Gap g;
    };
    vector<Alternate> extra;
    if ((tryAlternatives || (paths[baseIndex].errors == 1 &&
                             fit[baseIndex] != 850 && !queries.empty())) &&
        paths[baseIndex].text.size() >= 15) {
      int budget = 8;
      for (auto item : order) {
        // Two alternate contexts cover the useful boundary hypotheses while
        // keeping neural batches small on long, damaged strings.
        if (--budget < 0 || extra.size() >= 2)
          break;
        const auto &word = paths[item.index].text;
        if (word.size() < 15 || word.size() > 90)
          continue;
        auto [trial, pos, len] = matchFlanks(s, word);
        if (trial.empty() || trial.size() < 15)
          continue;
        auto ids = encode(trial);
        auto sameMask = [&](int r) {
          if (r < 0 || queries[r].mask != pos / 3 + 1 ||
              queries[r].ids.size() != ids.size())
            return false;
          for (int i = 0; i < ids.size(); ++i)
            if (i != pos / 3 + 1 && queries[r].ids[i] != ids[i])
              return false;
          return true;
        };
        if (sameMask(row) || any_of(extra.begin(), extra.end(),
                                    [&](auto &e) { return sameMask(e.g.row); }))
          continue;
        auto g = queueGap(std::move(ids), pos, len, false, queries);
        if (g.row >= 0)
          extra.push_back({std::move(trial), g});
      }
    }
    if (!queries.empty()) {
      auto scores = infer(queries);
      if (!scores.empty()) {
#ifdef TRACE_MLM
        cerr << "MLM " << s << " base=" << paths[baseIndex].text
             << " comps=" << comparisons.size() << " queries=" << queries.size() << "\n";
#endif
        winner = baseIndex;
        double best = paths[baseIndex].errors ? 0.0 : .55;
        for (auto &c : comparisons) {
          struct Stats {
            double sum = 0, lo = 0, hi = -1e9, rare = 0, n = 0, clipped = 0;
            void add(double x) {
              sum += x;
              lo = min(lo, x);
              hi = max(hi, x);
              rare += x < -8;
              n++;
              clipped += max(x, -7.);
            }
          } a, b;
          for (auto &t : c.terms)
            (t.sign < 0 ? a : b).add(scores[t.row * V + t.token]);
          if (!a.n || !b.n ||
              (c.terms.size() == 2 && (b.sum < -5 || b.sum < a.sum + 1.5)))
            continue;
          double diff[] = {
              b.sum - a.sum,        b.lo - a.lo, b.sum / b.n - a.sum / a.n,
              b.rare - a.rare,      b.hi - a.hi, b.n - a.n,
              b.clipped - a.clipped};
          double score = 0;
          for (int j = 0; j < 40; ++j)
            score += (inputs[c.index][j] - inputs[baseIndex][j]) *
                     semanticWeights[j];
          for (int j = 0; j < 7; ++j)
            score += diff[j] * semanticWeights[40 + j];
#ifdef TRACE_MLM
          cerr << "  alt=" << paths[c.index].text << " mlm=" << (b.sum-a.sum)
               << " sem=" << score << " best=" << best << "\n";
#endif
          if (score > best) {
            winner = c.index;
            best = score;
          }
        }
        // Build once, in a stable order for characters sharing a model
        // token. Only inspect characters with the required root length.
        static const auto byWidth = [] {
#include "proposal_forms.h"
          array<vector<Id>, 6> groups;
          for (unsigned c = 1; c < 65536; c++) {
            auto code = codeById[c];
            if (code && code->size() <= 5 && tokens[c] > 100 && c >= 0x3400 &&
                c <= 0x9fff &&
                !binary_search(begin(excluded), end(excluded) - 1, c))
              groups[code->size()].push_back(c);
          }
          return groups;
        }();
        struct Choice {
          Id selected;
          float margin;
        };
        auto bestCharacter = [&](const string &context, int pos, int span,
                                 const float *probs, float floor) {
          float bestScore = -1e9, runner = -1e9;
          Id selected = 0;
          for (Id c : byWidth[span]) {
            auto t = tokens[c];
            if (probs[t] < floor)
              continue;
            float score = localScore(context, pos, c, probs[t]);
            if (score > bestScore) {
              runner = bestScore;
              bestScore = score;
              selected = c;
            } else
              runner = max(runner, score);
          }
          return Choice{selected, bestScore - runner};
        };
        if (row >= 0 && secondary && paths[winner].errors >= 2 &&
            fit[winner] != 850) {
          const auto probs = scores.data() + row * V;
          auto [selected, lead] = bestCharacter(phrase, at, width, probs, -6);
          if (selected) {
            string proposal = phrase;
            proposal.replace(at, 3, text.at(selected));
            size_t idx = find_if(paths.begin(), paths.end(),
                                 [&](auto &x) { return x.text == proposal; }) -
                         paths.begin();
            if (idx != winner && !removesSpan(paths[winner].text, proposal)) {
              float confidence = probs[tokens[selected]];
              int saving = segment(paths[winner].text) - segment(proposal);
              // Avoid replacing one damaged character plus an intact neighbor
              // with a shorter rephrasing. The statistics are calculated
              // against the full original sequence, before neural reranking.
              const auto &before = paths[winner].text;
              const auto &f = inputs[winner];
              bool intact = f[15] && proposal.size() != before.size();
              bool strong = proposal.size() >= 21 && before.size() >= 21 &&
                            !intact && confidence > -2.5 && lead > 1.5 &&
                            saving >= -180 && fit[winner] != 340 &&
                            fit[winner] != 290;
              // Keep a one-key substitution or a pure double omission.
              // For separated slips and mixed edits, verify the original
              // reading before preferring a more frequent alternative.
              bool first = strong && !f[17] && !f[29];
              if (first && (f[30] || (f[16] && !f[38]))) {
                bool sameFlanks =
                    proposal.size() == before.size() &&
                    !proposal.compare(0, at, before, 0, at) &&
                    !proposal.compare(at + 3, string::npos, before, at + 3,
                                      string::npos);
                if (sameFlanks)
                  first = confidence > -2 &&
                          confidence - probs[tokens[id(before, at)]] > 4;
                else
                  first = confirmsBoundary(before, proposal, encode);
              }
              if (idx == paths.size()) {
                paths.push_back({paths[source].score - 100, 2, proposal, true});
                order.insert(order.begin() + min(size_t(3), order.size()),
                             {0, idx});
              }
              if (first)
                winner = idx;
            }
          }
        } else if (row >= 0 && !secondary &&
                   (winner == baseIndex ||
                    (!split && paths[winner].errors >= 2 &&
                     fit[winner] != 850 &&
                     paths[winner].text.size() == phrase.size() &&
                     !phrase.compare(0, at, paths[winner].text, 0, at) &&
                     !phrase.compare(at + 3, string::npos, paths[winner].text,
                                     at + 3, string::npos)))) {
          auto probs = scores.data() + row * V;
          float prev = probs[tokens[id(paths[winner].text, at)]];
          float peak = split ? -2.f : max(-5.f, prev + 2.f);
          Id chosen = 0;
          vector<pair<float, Id>> viable;
          for (Id c : byWidth[width]) {
            float value = probs[tokens[c]];
            if (!split && value > -7 &&
                tokens[c] != tokens[id(paths[winner].text, at)])
              viable.push_back({value, c});
            if (value > peak ||
                (chosen && value == peak &&
                 segment(text.at(c)) < segment(text.at(chosen)))) {
              chosen = c;
              peak = value;
            }
          }
          // Compare all candidates using the same two literal flanks.
          Id current = id(paths[winner].text, at);
          float margin = 0;
          bool scored = false;
          if (!split && paths[winner].errors >= 2 && codeById[current] &&
              codeById[current]->size() == width) {
            float base = localScore(phrase, at, current, prev);
            for (auto &[prob, c] : viable) {
              float delta = localScore(phrase, at, c, prob) - base;
              if (!scored || delta > margin) {
                scored = true;
                margin = delta;
                chosen = c;
                peak = prob;
              }
            }
          }
          // Adding hypotheses below can reallocate paths. Keep an owned
          // copy of the full sentence before inserting any candidate.
          const string anchored = phrase;
          if (chosen) {
            string proposal = phrase;
            proposal.replace(at, split ? 6 : 3, text.at(chosen));
            if (split &&
                (chosen == id(phrase, at) || chosen == id(phrase, at + 3)))
              proposal = phrase;
            int saving = segment(paths[winner].text) - segment(proposal);
            bool promote =
                peak - prev + min(saving, 500) / 250. > 5 && peak > -3;
            size_t idx = 0;
            while (idx < paths.size() && paths[idx].text != proposal)
              ++idx;
            if (idx == paths.size()) {
              paths.push_back({paths[baseIndex].score - 1, 2, proposal, true});
              order.insert(order.begin() + 1, {0, idx});
            }
            if (split)
              promote = peak > -.65 && saving > 700;
            if (scored)
              promote = margin > 1.25f && peak > -5;
            if (promote)
              winner = idx;
            else if (peak > -3 && idx != winner) {
              auto it = find_if(order.begin(), order.end(),
                                [&](auto &x) { return x.index == idx; });
              if (it != order.end() && it > order.begin() + 1)
                rotate(order.begin() + 1, it, it + 1);
            }
          }
          // Use the same inference for lower-ranked alternatives. Leave
          // the top two options and the chosen spelling undisturbed.
          for (auto &[value, c] : viable) {
            const auto a = id(anchored, at - 3), b = id(anchored, at + 3);
            int links = spoken(a, c) + spoken(c, b) + spoken(a, c, b);
            int pairs = weight(a, c) + weight(c, b) + weight(a, c, b);
            value += min(1.8f, links / 350.f + pairs / 650.f);
          }
          stable_sort(viable.begin(), viable.end(), [](auto a, auto b) {
            return a.first != b.first ? a.first > b.first
                                      : segment(text.at(a.second)) <
                                            segment(text.at(b.second));
          });
          int used = 0;
          int lastToken = -1;
          for (auto [value, c] : viable) {
            if (used >= 3)
              break;
            if (tokens[c] == lastToken ||
                (chosen && tokens[c] == tokens[chosen]))
              continue;
            lastToken = tokens[c];
            string other = anchored;
            other.replace(at, 3, text.at(c));
            auto found =
                find_if(paths.begin(), paths.end(),
                        [&](const auto &p) { return p.text == other; });
            if (found != paths.end())
              continue;
            size_t pos = min(order.size(), size_t(3 + used * 3));
            order.insert(order.begin() + pos, {0, paths.size()});
            paths.push_back({paths[baseIndex].score - 200 - used * 100, 2,
                             std::move(other), true});
            ++used;
          }
        }
        // One extra comparison at most. An uncertain mask may supply
        // a candidate, but never overturn a simple one-key correction.
        bool verified = false;
        for (auto &candidate : extra) {
          auto [r, pos, len, unused] = candidate.g;
          const auto probs = scores.data() + r * V;
          auto [selected, lead] =
              bestCharacter(candidate.phrase, pos, len, probs, -4);
          if (!selected)
            continue;
          auto proposal = candidate.phrase;
          proposal.replace(pos, 3, text.at(selected));
          const auto &before = paths[winner].text;
          if (proposal == before || removesSpan(before, proposal))
            continue;
          bool promote =
              !verified && tryAlternatives && winner < inputs.size() &&
              paths[winner].errors >= 2 && !inputs[winner][17] &&
              !inputs[winner][29] && fit[winner] != 850 && fit[winner] != 340 &&
              fit[winner] != 290 && probs[tokens[selected]] > -2 &&
              lead > 1.5f && segment(before) - segment(proposal) >= -180;
          if (promote) {
            verified = true;
            promote = confirmsBoundary(before, proposal, encode);
          }
          size_t index =
              find_if(paths.begin(), paths.end(),
                      [&](const Path &p) { return p.text == proposal; }) -
              paths.begin();
          if (index == paths.size()) {
            order.insert(order.begin() + min(order.size(), size_t(5)),
                         {0, paths.size()});
            paths.push_back(
                {paths[baseIndex].score - 150, 2, std::move(proposal), true});
          }
          if (promote) {
            winner = index;
            break;
          }
        }
      }
    }
  }
#endif
  auto old = std::move(paths);
  paths.clear();
  paths.reserve(old.size());
  paths.push_back(std::move(old[winner]));
  for (const auto &item : order)
    if (item.index != winner)
      paths.push_back(std::move(old[item.index]));
}
// A single adjacent substitution can otherwise split two or more roots
// into extra characters. Only consider nearby, already decoded readings.
static void protectBoundaries(const string &s, vector<Path> &paths) {
  if (paths.size() < 2 || paths.front().errors < 2 ||
      paths.front().text.size() < 18 || personal.count(s))
    return;
  const auto &top = paths.front();
  for (size_t i = 1; i < min(size_t(5), paths.size()); ++i) {
    const auto &p = paths[i];
    if (p.errors != 1 || p.text.size() % 3 ||
        p.text.size() + 6 > top.text.size() || p.score < top.score - 350)
      continue;
    if (evidence(s, p.text) == 260) {
      rotate(paths.begin(), paths.begin() + i, paths.begin() + i + 1);
      return;
    }
  }
}
// A repeated final key can be missed. Prefer an existing close reading
// which accounts for the trailing keys over discarding them as noise.
// Do not complete a sentence without input, or reuse a doubled last key
// of the preceding character as evidence of a new character.
static void retainEnding(const string &s, vector<Path> &paths) {
  if (s.size() < 10 || paths.size() < 2 || !paths[0].errors ||
      paths[0].text.size() < 9 || paths[0].text.size() % 3 || personal.count(s))
    return;
  const auto &top = paths.front();
  size_t offset = 0, differences = 0;
  for (size_t i = 0; i < top.text.size(); i += 3) {
    auto code = codeById[id(top.text, i)];
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8)
    // The statistical decoder can consume a missed repeat as a literal
    // single-key radical. Require a stronger phrase and an already damaged
    // prefix. A correctly typed standalone character always stays literal.
    if (code && code->size() == 1 && i + 3 == top.text.size() && differences &&
        offset + 1 == s.size() && offset >= 4 && s[offset] == code->front() &&
        s[offset] != s[offset - 1]) {
      for (auto it = paths.begin() + 1; it != paths.end(); ++it) {
        if (it->text.size() != top.text.size() || it->score < top.score + 100 ||
            it->errors > top.errors + 1 ||
            it->text.compare(0, i, top.text, 0, i))
          continue;
        auto alt = codeById[id(it->text, i)];
        if (alt && alt->size() == 2 && alt->front() == s[offset] &&
            alt->back() == s[offset] && segment(it->text) < segment(top.text)) {
          rotate(paths.begin(), it, it + 1);
          break;
        }
      }
      return;
    }
#endif
    if (!code || offset + code->size() >= s.size())
      return;
    for (char k : *code)
      if (s[offset++] != k && ++differences > 2)
        return;
  }
  if (offset < 4 || s.size() - offset > 4 || s[offset] == s[offset - 1])
    return;
  auto prev = codeById[id(top.text, top.text.size() - 3)];
  if (s.compare(offset - prev->size(), prev->size(), *prev))
    return;
  for (auto it = paths.begin() + 1; it != paths.end(); ++it) {
    if (it->text.size() != top.text.size() + 3 || it->score < top.score - 300 ||
        it->errors > top.errors ||
        it->text.compare(0, top.text.size(), top.text))
      continue;
    auto code = codeById[id(it->text, top.text.size())];
    if (code && code->size() == s.size() - offset + 1 &&
        code->back() == (*code)[code->size() - 2] &&
        !s.compare(offset, string::npos, *code, 0, code->size() - 1)) {
      rotate(paths.begin(), it, it + 1);
      return;
    }
  }
}
#if !(defined(__APPLE__) && defined(CJ_MLM)) && !defined(CJ_Q8)
#include "portable_context.h"
#include "sentence_context.h"
#include "review.h"
#endif
#include "variant_match.h"
} // namespace bridge
