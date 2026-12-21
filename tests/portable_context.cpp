// Compile in C++17 without CJ_MLM. Run next to pack/cjtw.bin and cjtw.window.
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
int main() {
  assert(init("pack/cjtw.bin"));
  auto &model = bridge::windowModel;
  assert(!model.data.empty());
  vector<Path> ranked;
  for (int index = 0; index < 15; ++index)
    ranked.push_back({-index, 1, to_string(index)});
  vector<pair<double, string>> reserve = {
      {1.5, "補字"}, {0.1, "0"}, {0.3, "替代"}, {0.4, "替代"}};
  bridge::extend(ranked, reserve);
  for (int index = 0; index < 9; ++index)
    assert(ranked[index].text == to_string(index));
  assert(ranked.size() == 17 && ranked[9].text == "替代" &&
         ranked[11].text == "補字");
  assert(decode("opdheeqkljlvndklgniymlmoos").find("他反對妻子在外工作 ") !=
         string::npos);
  auto left = model.infer("她弟弟學習很認真", 6, 4);
  auto masked = model.infer("她弟的學習很認真", 6, 4);
  auto right = model.infer("她弟弟明天不在家", 6, 4);
  assert(!left.empty() && left == masked && left != right);
  auto prefix = model.infer("她弟弟學習很認真", 9, 3);
  assert(prefix != model.infer("你今天學習很認真", 9, 3));
  for (auto x : left)
    assert(isfinite(x));
  for (auto [key, word] : vector<pair<string, string>>{
           {"hqiduphghuqauqymhapijllnpqmbaalpjmmu", "我想先把手上的事情做完"},
           {"niymwslmykmebonfbohhhoamikpblboooj", "外面下大雨你記得帶傘"},
           {"mlwkydhmlinotblnhghuothbocshmbhyrhnejmyodfbw", "更新之前先備份一下設定檔"},
           {"mgbuuklgyymrowjrbzradmibppmfibppjbmmqytvjvvgyhv", "現在這個版本能不能直接安裝"},
           {"opdphhhmbcolhhhdkkyymrowjragdicytg", "他必須修理這個時鐘"},
           {"onfhdrvpdubyfyifhdprsqf", "你和她很熟悉嗎"},
           {"hqioanthluetlbytaphqioanhapijwj", "我們很滿意我們的車"}}) {
    assert(decode(key).find(word + " ") == 0);
    string exact;
    for (size_t i = 0; i < word.size(); i += 3)
      exact += bridge::roots.at(word.substr(i, 3)).code;
    assert(decode(exact).find(word + " ") == 0);
  }
  // A grammar-equivalent pronoun must not replace an exact spelling.
  for (auto [key, expected] :
       vector<pair<string, string>>{{"hqigrtrtgnovnf", "我喜歡妳"},
                                    {"jcbbrgrtrtgnovnf", "窩喜歡妳"},
                                    {"hqihapikhxhundamyo", "我的大兒子是"},
                                    {"jwjcceqqjehoicn", "實用技術"}})
    assert(decode(key).find(expected + " ") == 0);

  // Typing 我 (hqi) one column to the right gives jwo.
  assert(bridge::motorEvidence("jwogrtrtgnovnf", "我喜歡妳") > 0);
  assert(bridge::motorEvidence("jwogrtrtgnovng", "我喜歡妳") > 0);
  assert(!bridge::motorEvidence("jwugrtrtgnovnf", "我喜歡妳"));
  assert(!bridge::motorEvidence("jwogrtrtgnovn", "我喜歡妳"));
  assert(!bridge::motorEvidence("hqigrtrtgnovnf", "我喜歡妳"));
  for (string word : {"人人討厭自作聰明的人", "汙染物的排放量年年減少", "黏著語有許多後綴"}) {
    string typed;
    for (size_t i = 0; i < word.size(); i += 3)
      typed += bridge::roots.at(word.substr(i,3)).code;
    assert(decode(typed).find(word + " ") == 0);
  }

  // Cached results must retain the scored token and both boundary pads.
  bridge::WindowCache cache;
  for (auto &phrase : vector<string>{"她弟弟學習很認真", "她弟的學習很認真",
                                     "我已經在捷運站門口等你了", "我喜歡妳",
                                     "她弟弟學習很認真"}) {
    Path candidate{0, 2, phrase};
    string typed;
    for (size_t i = 0; i < phrase.size(); i += 3)
      typed += bridge::roots.at(phrase.substr(i, 3)).code;
    bridge::WindowCache empty;
    auto actual = bridge::sentenceEvidence(typed, candidate, 0, cache);
    assert(actual == bridge::sentenceEvidence(typed, candidate, 0, empty));
  }
  auto absent = bridge::WindowModel{};
  absent.load("pack/does-not-exist.window");
  assert(absent.infer("不會出現", 3, 2).empty());
  auto invalid = bridge::WindowModel{};
  invalid.load("pack/cjtw.roots");
  assert(invalid.data.empty());
}
