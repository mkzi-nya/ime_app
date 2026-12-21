#define CLI
#define main engine_main
#include "../engine/native/engine.cpp"
#undef main
int main() {
  using namespace bridge;
  if (!init("pack/cjtw.bin") || !masked::embedding)
    return 1;
#include "../engine/native/proposal_forms.h"
  vector<Id> pool[6];
  for (unsigned c = 0x3400; c <= 0x9fff; c++)
    if (codeById[c] && codeById[c]->size() <= 5 && masked::tokens[c] > 100 &&
        !binary_search(begin(excluded), end(excluded) - 1, c))
      pool[codeById[c]->size()].push_back(c);
  string w;
  vector<masked::Query> q;
  vector<pair<string, int>> rows;
  auto flush = [&]() {
    if (q.empty())
      return;
    auto p = masked::infer(q);
    if (p.empty())
      exit(2);
    for (int j = 0; j < q.size(); j++) {
      auto &[s, at] = rows[j];
      Id gold = id(s, at);
      auto probs = p.data() + masked::V * j;
      vector<pair<float, Id>> ranked;
      for (auto c : pool[codeById[gold]->size()])
        if (probs[masked::tokens[c]] > -13)
          ranked.emplace_back(probs[masked::tokens[c]], c);
      int count = min(15, int(ranked.size()));
      partial_sort(ranked.begin(), ranked.begin() + count, ranked.end(),
                   greater<>());
      if (count < 2)
        continue;
      for (int i = 0; i < count; ++i) {
        auto [v, c] = ranked[i];
        cout << s << ' ' << at << ' ' << text.at(c) << ' ' << (gold == c);
        for (double d : localFeatures(s, at, c, v))
          cout << ' ' << d;
        cout << '\n';
      }
    }
    rows.clear();
    q.clear();
  };
  while (cin >> w) {
    vector<int> x{101};
    for (int i = 0; i < w.size(); i += 3)
      x.push_back(masked::tokens[id(w, i)]);
    x.push_back(511);
    x.push_back(102);
    for (int i = 3; i + 3 < w.size(); i += 3) {
      auto code = codeById[id(w, i)];
      if (!code || code->size() < 2 || code->size() > 5)
        continue;
      q.push_back({x, i / 3 + 1});
      rows.emplace_back(w, i);
      if (q.size() >= 24)
        flush();
    }
  }
  flush();
}
