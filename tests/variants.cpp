#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
#include <sstream>
int main() {
  assert(init("pack/cjtw.bin"));
  const string initial = "污染物的排放量年年減少",
               expected = "汙染物的排放量年年減少";
  auto encode = [](const string &phrase) {
    string k;
    for (size_t i = 0; i < phrase.size(); i += 3)
      k += bridge::roots.at(phrase.substr(i, 3)).code;
    return k;
  };
  auto key = encode(expected);
  vector<Path> original = {{20, 2, initial}};
  auto paths = original;
  bridge::matchVariant(key, paths);
  assert(paths.size() == 2 && paths[0].text == expected &&
         paths[1].text == initial);
  paths = original;
  bridge::matchVariant(encode(initial), paths);
  assert(paths.size() == 1 && paths[0].text == initial);
  paths = original;
  personal[key] = initial;
  bridge::matchVariant(key, paths);
  assert(paths.size() == 1 && paths[0].text == initial);
  personal.clear();
  paths = original;
  paths.push_back({10, 0, expected});
  bridge::matchVariant(key, paths);
  assert(paths.size() == 2 && paths[0].text == expected);
  key[0] = 'x';
  paths = original;
  bridge::matchVariant(key, paths);
  assert(paths.size() == 1);
  // Distinct dictionary spellings can normalize to one display string.
  for (auto sample :
       {"oamcoryrhjryrcru", "yrcruhapininizfgthg", "opdywlvycrunnojicvi"}) {
    istringstream in(decode(sample));
    string candidate;
    int score, errors;
    set<string> seen;
    while (in >> candidate >> score >> errors)
      assert(seen.insert(candidate).second);
    assert(seen.size() == 15);
  }
}
