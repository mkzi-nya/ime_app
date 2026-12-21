#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
int main() {
  assert(init("pack/cjtw.bin"));
  auto learn = [](string text) {
    string key;
    for (size_t i = 0; i < text.size(); i += 3)
      key += bridge::roots.at(text.substr(i, 3)).code;
    assert(key[0] == 'h');
    key[0] = 'j';
    personal[key] = text;
    typing::dirty = true;
    typing::rebuild();
  };
  learn("我知道");
  learn("我喜歡");
  assert(typing::discount['j']['h'] == 0);
  learn("我可以");
  assert(typing::discount['j']['h'] == 60);
  assert(typing::discount['h']['j'] == 0);
  personal.clear();
  typing::dirty = true;
  typing::rebuild();
  assert(!typing::discount['j']['h']);
  // 我 is hqi. Every letter of jwo is exactly one column to the right.
  auto recovers = [](string typed) {
    vector<vector<State>> states(typed.size() + 1);
    typing::displaced(typed, typed.size(), 0, states);
    assert(states[typed.size() - 1].empty());
    for (auto state : states[0]) {
      const auto &node = nodes[state.id];
      auto term = blob + node.offset;
      for (int i = 0; i < node.terms; ++i) {
        term += 2;
        if (string_view(term) == "我")
          return true;
        term += strlen(term) + 1;
      }
    }
    return false;
  };
  assert(recovers("jwo"));
  assert(recovers("gwu"));
  assert(recovers("gau"));
  assert(!recovers("gpu"));
  vector<vector<State>> prefix(4);
  typing::displaced("jwo", 3, 0, prefix, true);
  assert(!prefix[0].empty() && prefix[1].empty() && prefix[2].empty());
  assert(!recovers("gwo")); // mixed directions
  assert(!recovers("jwi")); // last key already correct
  assert(!recovers("hqi"));

}
