// Compare cold decoding against continuous input, backspacing and retyping.
// No installation or access to the user's selection history is required.
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>

int main() {
  if (!init("pack/cjtw.bin"))
    return 1;
  string key;
  size_t tested = 0;
  while (cin >> key) {
    last.clear();
    auto expected = decode(key);
    last.clear();
    for (size_t n = 1; n < key.size(); ++n)
      decode(key.substr(0, n));
    if (decode(key) != expected) {
      cerr << "prefix mismatch at case " << tested << endl;
      return 2;
    }
    decode(key + "q");
    decode(key.substr(0, key.size() / 2));
    if (decode(key) != expected) {
      cerr << "backspace mismatch at case " << tested << endl;
      return 3;
    }
    ++tested;
  }
  cout << "consistent prefixes and edits " << tested << endl;
  return tested ? 0 : 4;
}
