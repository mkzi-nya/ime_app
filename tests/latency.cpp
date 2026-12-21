#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <chrono>
using Clock = chrono::steady_clock;
int main(int argc, char **argv) {
  auto start = Clock::now();
  if (!init("pack/cjtw.bin"))
    return 1;
  ifstream selections(argc > 1 ? argv[1] : "/dev/null");
  string k, w;
  int uses;
  while (selections >> k >> w >> uses) {
    personal[k] = w;
    recall::counts[k] = uses;
  }
  decode("hqi");
  cout << "init ms "
       << chrono::duration<double, milli>(Clock::now() - start).count() << endl;
  vector<double> normal, longer;
  vector<string> words;
  while (cin >> k)
    words.push_back(k);
  for (int j = 0; j < 6; ++j)
    for (auto &word : words)
      for (size_t n = 1; n <= word.size(); ++n) {
        auto begin = Clock::now();
        decode(word.substr(0, n));
        double ms =
            chrono::duration<double, milli>(Clock::now() - begin).count();
        (n > 24 ? longer : normal).push_back(ms);
      }
  for (auto &v : {normal, longer}) {
    if (v.empty())
      continue;
    auto x = v;
    sort(x.begin(), x.end());
    cout << x.size() << " median " << x[x.size() / 2] << " p95 "
         << x[x.size() * 95 / 100] << " p99 " << x[x.size() * 99 / 100]
         << " max " << x.back() << endl;
  }
}
