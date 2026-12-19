// Build and run from build/ with the generated tables.
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
static string first(string key) {
  auto result = decode(key);
  return result.substr(0, result.find(" "));
}
static void reset() {
  personal.clear();
  last.clear();
  habits::cacheKey.clear();
  habits::recent.clear();
  habits::dirty = true;
}
int main() {
  assert(init("pack/cjtw.bin"));
  for (string k : {"jcbbrgrtetgnovnfetw", "jcbbrgrtttgnovnfttw",
                   "jcbbrgrtdtgnovnfdtw", "jcbbrgrtrtgnovnfrtw"}) {
    for (size_t n = 1; n < k.size(); n++)
      decode(k.substr(0, n));
    assert(first(k) == "窩喜歡妳喵");
  }
  assert(first("jwjcceqqjehoicn") == "實用技術");
  personal["jcbbrgrtrtgnoesp"] = "窩喜歡泥";
  habits::rebuild();
  assert(habits::rules.empty());
  personal["jcbbrbbpeesp"] = "窩愛泥";
  habits::dirty = true;
  habits::rebuild();
  assert(habits::rules.size() == 2);
  assert(first("jcbbrgrtetgnovnfetw") == "窩喜歡妳喵");
  personal["jcbbrgrtetgnovnf"] = "窩喜歡妳";
  last.clear();
  assert(first("jcbbrgrtetgnovnfetw") == "窩喜歡妳喵");
  assert(first("jcbbrxyzwtgnoesp") == "窩喜歡泥");
  assert(first("jcbbrgrtrqazxesp") == "窩喜歡泥");
  assert(first("hqigrtrtgnoonf") == "我喜歡你");
  assert(decode("hqigrtrtgnoonf").find("窩喜歡泥") != string::npos);
  assert(first("jcvbrgrtrtgnoesp") == "窩喜歡泥");
  assert(first("jcbbrgrtrtgnoesq") == "窩喜歡泥");
  assert(first("jcbbrdupesp") == "窩想泥");
  assert(first("eesp") == "水泥");
  assert(first("hayfjcbbr") == "鳥窩");
  reset();
  for (int i = 0; i < 10; i++)
    habits::observe("很豪");
  habits::rebuild();
  assert(habits::rules.empty());
  habits::observe("挺豪");
  habits::rebuild();
  for (auto &r : habits::rules)
    cout << r.typed << " -> " << r.plain << endl;
  assert(decode("hoavvnd").find("很豪") != string::npos);
  reset();
  for (auto w : {"朕喜", "朕覺", "朕想", "朕愛"})
    habits::observe(w);
  habits::rebuild();
  for (auto &r : habits::rules)
    cout << r.typed << " -> " << r.plain << endl;
  assert(decode("hqidup").find("朕想") != string::npos);
  reset();
  assert(decode("hqidup").find("朕想") == string::npos);
}
