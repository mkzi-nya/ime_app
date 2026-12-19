#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
#include <random>
int main() {
  assert(init("pack/cjtw.bin"));
  string key = "jcbbrgrtrtgnovnfrtw", word = "窩喜歡妳喵";
  vector<string> samples;
  mt19937 rng(32);
  for (int i = 0; i < 120; i++) {
    auto s = key;
    for (int j = 0; j < 4; j++) {
      int k = j * 5 + rng() % 4;
      if (i % 3 == 0)
        s[k] = 'a' + ((s[k] - 'a' + 1 + rng() % 25) % 26);
      else if (j == 0)
        s.erase(k, 1);
      else if (j == 1)
        s.insert(k, "w");
      else if (j == 2)
        swap(s[k], s[k + 1]);
      else
        s[k] = 'x';
    }
    if (i % 3 == 2) {
      s[0] = 'w';
      s.back() = 'y';
    }
    samples.push_back(s);
  }
  for (int times : {0, 1, 3}) {
    if (times) {
      personal[key] = word;
      recall::counts[key] = times;
    }
    last.clear();
    recall::dirty = habits::dirty = true;
    int first = 0, any = 0;
    for (auto &s : samples) {
      auto result = decode(s);
      first += result.find(word) == 0;
      any += result.find(word) != string::npos;
    }
    cout << times << " " << first << " " << any << endl;
    if (times == 3)
      assert(any >= 115);
  }
  for (string s :
       {"kcbbrgrtetgnovnfeew", "jcbbrgrtetgnovnfetw", "jcbbrgrtrtgnovnf",
        "jcbbrgrtrtgnoonfrtw", "hqigrtrtgnoonf"}) {
    auto r = decode(s);
    cout << s << " " << r.substr(0, r.find('\n')) << endl;
  }
}
