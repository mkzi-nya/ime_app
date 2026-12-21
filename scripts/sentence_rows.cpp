#include <sstream>
// Build with C++17. Read lines of reference text and typed keys from
// standard input. Run next to the portable pack, including cjtw.window.
#define CJ_COLLECT_SENTENCES
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
int main() {
  if (!init("pack/cjtw.bin") || bridge::windowModel.data.empty())
    return 1;
  string word, key;
  bridge::WindowCache cache;
  while (cin >> word >> key) {
    istringstream rows(decode(key));
    Path p;
    int index = 0;
    if (key.size() < 10)
      continue;
    while (index < 5 && rows >> p.text >> p.score >> p.errors) {
      if (!index && p.text.size() < 12)
        break;
      auto values = bridge::sentenceEvidence(key, p, index, cache);
      cout << word << ' ' << key << ' ' << index << ' ' << p.text;
      for (auto value : values)
        cout << ' ' << value;
      cout << '\n';
      ++index;
    }
  }
}
