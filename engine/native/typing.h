// Infer directional slips only from different committed phrases with a
// single, unambiguous neighbouring-key substitution. No raw event logging.
namespace typing {
static int discount[128][128];
static bool dirty = true;
static void rebuild() {
  if (!dirty)
    return;
  dirty = false;
  for (auto &row : discount)
    fill(row, row + 128, 0);
  map<pair<int, int>, set<string>> evidence;
  for (auto &[typed, word] : personal) {
    if (typed.size() < 7 || word.size() < 9 || word.size() % 3)
      continue;
    string expected;
    for (size_t i = 0; i < word.size(); i += 3) {
      auto it = bridge::roots.find(word.substr(i, 3));
      if (it == bridge::roots.end()) {
        expected.clear();
        break;
      }
      expected += it->second.code;
    }
    if (expected.size() != typed.size())
      continue;
    size_t i = 0;
    while (i < typed.size() && typed[i] == expected[i])
      ++i;
    if (i == typed.size() ||
        typed.compare(i + 1, string::npos, expected, i + 1))
      continue;
    unsigned char a = typed[i], b = expected[i];
    if (a < 128 && b < 128 && penalty[a][b] == 490)
      evidence[{a, b}].insert(word);
  }
  for (auto &[pair, words] : evidence)
    if (words.size() >= 3)
      discount[pair.first][pair.second] = min(140, 20 * (int)words.size());
}

static void displaced(const string &s, int i, unsigned root,
                      vector<vector<State>> &q, bool prefixOnly = false) {
  const bool reachesEnd = i + 1 == q.size();
  const bool atEdge = reachesEnd || i <= 5;
  auto walk = [&](auto &&self, unsigned node, int length, int direction,
                  bool slipped) -> void {
    for (unsigned j = nodes[node].base; j < nodes[node + 1].base; ++j) {
      unsigned char key = s[i - 1 - length], letter = nodes[j].letter;
      if (key >= 128 || letter >= 128)
        continue;
      int off = offsets[key][letter];
      int span = length + 1;
      auto advance = [&](int shift, bool exception) {
        if (span >= (exception ? 3 : 2) && (!prefixOnly || span == i) &&
            (!exception || span == i || reachesEnd))
          q[i - span].push_back(
              {j, 820 + span * 85 + (exception ? 250 : 0), 1});
        if (span < 5 && span < i)
          self(self, j, span, shift, exception);
      };
      if (off && (!direction || direction == off))
        advance(off, slipped);
      if (atEdge && !slipped && penalty[key][letter] == 490) {
        int side = (letter == 'q' || letter == 'a' || letter == 'z')   ? -1
                   : (letter == 'p' || letter == 'l' || letter == 'm') ? 1
                                                                       : 0;
        if (side && (!direction || side == direction))
          advance(side, true);
      }
    }
  };
  walk(walk, root, 0, 0, false);
}
} // namespace typing
