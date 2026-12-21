// Learn only from selected text. Distinct neighbours, not repeated keystrokes,
// provide evidence. Similar pronunciation is a prior, never a substitution
// rule.
#include <fstream>
#include <map>
#include <set>
namespace habits {
struct Character {
  string code, sound;
};
struct Rule {
  string typed, plain, source, target;
  set<string> evidence;
};
static unordered_map<string, Character> chars;
static unordered_map<string, string> neighbours;
static vector<Rule> rules;
static vector<string> recent;
static bool dirty = true;
static string cacheKey;
static vector<vector<Path>> cache;
static void load(const string &file) {
  ifstream in(file.substr(0, file.find_last_of('/') + 1) + "cjtw.habits");
  string c, k, p;
  while (in >> c && c != "-" && in >> k >> p)
    if (c.size() == 3)
      chars[c] = {k, p};
  while (in >> c)
    if (c.size() > 4)
      neighbours[c.substr(0, 4)] = c.substr(4);
}
static void observe(const string &word) {
  if (word.size() != 6)
    return;
  if (recent.size() >= 128)
    recent.erase(recent.begin());
  recent.push_back(word);
  dirty = true;
}
static void rebuild() {
  if (!dirty)
    return;
  dirty = false;
  rules.clear();
  map<string, set<string>> contexts;
  map<string, string> first;
  set<string> repeated;
  auto collect = [&](const string &w) {
    if (w.size() < 6)
      return;
    for (size_t i = 0; i < w.size();) {
      unsigned char c = w[i];
      size_t n = c < 128 ? 1 : c < 224 ? 2 : c < 240 ? 3 : 4;
      if (n == 3 && i + 6 <= w.size() && ((unsigned char)w[i + 3] >> 4) == 14) {
        string a = w.substr(i, 3), b = w.substr(i + 3, 3);
        for (auto &symbol : {a, b}) {
          auto result = first.emplace(symbol, w);
          if (!result.second && result.first->second != w)
            repeated.insert(symbol);
        }
        contexts[a].insert("<" + b);
        contexts[b].insert(">" + a);
      }
      i += n;
    }
  };
  for (auto &e : personal)
    collect(e.second);
  for (auto &w : recent)
    collect(w);
  for (auto &[typed, ctx] : contexts) {
    if (ctx.size() < 2 || !repeated.count(typed) || !chars.count(typed))
      continue;
    map<string, set<string>> votes;
    for (auto &side : ctx) {
      auto it = neighbours.find(side);
      if (it == neighbours.end() || it->second.find(typed) != string::npos)
        continue;
      auto &list = it->second;
      for (size_t i = 0; i + 3 <= list.size() && i < 144; i += 3) {
        string plain = list.substr(i, 3);
        if (!chars.count(plain))
          continue;
        bool sound = chars[plain].sound == chars[typed].sound;
        if (sound || i < 36)
          votes[plain].insert(side);
      }
    }
    int best = 0, second = 0;
    Rule rule;
    for (auto &[plain, sides] : votes) {
      bool sound = chars[plain].sound == chars[typed].sound;
      if (sides.size() < (sound ? 2 : 4))
        continue;
      int strength = sides.size() * 12 + (sound ? 7 : 0);
      for (auto &side : sides)
        strength += 24 / (3 + neighbours[side].find(plain) / 3);
      if (strength > best) {
        second = best;
        best = strength;
        rule = {typed, plain, chars[typed].code, chars[plain].code, sides};
      } else
        second = max(second, strength);
    }
    if (best > second && rule.source.size() >= 2 && rule.source != rule.target)
      rules.push_back(rule);
  }
  sort(rules.begin(), rules.end(), [](const Rule &a, const Rule &b) {
    return a.source.size() > b.source.size();
  });
}
static bool applies(const Rule &r, const string &text, size_t i,
                    bool familiar) {
  auto check = [&](const string &side) {
    if (r.evidence.count(side))
      return true;
    auto it = neighbours.find(side);
    return !familiar && it != neighbours.end() &&
           it->second.find(r.plain) < 144 &&
           it->second.find(r.typed) == string::npos;
  };
  return (i >= 3 && check(">" + text.substr(i - 3, 3))) ||
         (i + 6 <= text.size() && check("<" + text.substr(i + 3, 3)));
}
static void adapt(const string &s, vector<Path> &ranked) {
  if (s.size() < 5 || chars.empty())
    return;
  rebuild();
  if (rules.empty())
    return;
  string normal;
  vector<const Rule *> used;
  vector<size_t> positions;
  int slips = 0;
  for (size_t i = 0; i < s.size();) {
    const Rule *hit = nullptr;
    for (auto &r : rules)
      if (!s.compare(i, r.source.size(), r.source)) {
        hit = &r;
        break;
      }
    // Allow one bad root on a learned spelling at a sentence boundary.
    // Do not displace an exact reading or guess boundaries inside other codes.
    if (!hit && !slips && ranked.front().errors && s.size() >= 8) {
      for (auto &r : rules) {
        size_t n = r.source.size();
        if (n < 3 || n + i > s.size() || (i != 0 && i + n != s.size()))
          continue;
        int diff = 0;
        for (size_t j = 0; j < n; j++)
          diff += s[i + j] != r.source[j];
        if (diff == 1 && s.compare(i, n, r.target) != 0) {
          hit = &r;
          slips = 1;
          break;
        }
      }
    }
    if (!hit) {
      normal += s[i++];
      continue;
    }
    positions.push_back(i);
    normal += hit->target;
    i += hit->source.size();
    used.push_back(hit);
  }
  if (!used.empty() && normal.size() <= 100 && normal != s) {
    // Separate prefix cache so the alternative pass cannot evict the literal
    // one.
    if (cache.empty())
      cache = {{{0, 0, ""}}};
    // A newly recognized suffix may follow a long literal sentence.
    // Seed that alternative from the already computed prefix instead of
    // decoding the entire sentence again on a single keystroke.
    size_t common = 0;
    while (common < normal.size() && common < last.size() &&
           normal[common] == last[common])
      ++common;
    if (common && (cacheKey.size() < common ||
                   cacheKey.compare(0, common, normal, 0, common))) {
      cache.assign(dp.begin(), dp.begin() + common + 1);
      cacheKey.assign(normal, 0, common);
    }
    swap(cache, dp);
    swap(cacheKey, last);
    auto alternatives = baseDecode(normal);
    swap(cache, dp);
    swap(cacheKey, last);
    for (auto p : alternatives) {
      size_t from = 0;
      bool matched = true;
      for (size_t index = 0; index < used.size(); index++) {
        auto rule = used[index];
        auto i = p.text.find(rule->plain, from);
        if (i == string::npos || !applies(*rule, p.text, i, false)) {
          matched = false;
          break;
        }
        if ((index == 0 && positions[index] == 0 && i != 0) ||
            (index + 1 == used.size() &&
             positions[index] == s.size() - rule->source.size() &&
             i + 3 != p.text.size())) {
          matched = false;
          break;
        }
        p.text.replace(i, 3, rule->typed);
        from = i + 3;
      }
      if (!matched)
        continue;
      p.score -= 200 + slips * 600;
      p.errors += slips;
      if (p.errors > 1 + s.size() / 4)
        continue;
      bool promote = ranked.empty() ||
                     (ranked.front().errors > 0 &&
                      (ranked.front().slip != repeatedSlip || !p.errors) &&
                      p.score > ranked.front().score + 80);
      auto pos = find_if(ranked.begin(), ranked.end(),
                         [&](auto &x) { return x.text == p.text; });
      if (pos != ranked.end() && !promote)
        break;
      if (pos != ranked.end())
        ranked.erase(pos);
      ranked.insert(ranked.begin() + (promote || ranked.empty() ? 0 : 1), p);
      break;
    }
  }
  // Keep a standard spelling first unless the user explicitly selected the
  // alternative for this exact input (handled by the Lua selection memory).
  if (!ranked.empty() && ranked.front().text.size() >= 6) {
    Path variant = ranked.front();
    for (auto &r : rules) {
      size_t i = 0;
      while ((i = variant.text.find(r.plain, i)) != string::npos) {
        if (applies(r, variant.text, i, true))
          variant.text.replace(i, 3, r.typed);
        i += 3;
      }
    }
    if (variant.text != ranked.front().text) {
      ranked.erase(remove_if(ranked.begin() + 1, ranked.end(),
                             [&](auto &p) { return p.text == variant.text; }),
                   ranked.end());
      ranked.insert(ranked.begin() + 1, variant);
    }
  }
  if (ranked.size() > 15)
    ranked.resize(15);
}
} // namespace habits
