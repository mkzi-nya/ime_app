// Regression checks for adjacent omissions, including incremental decoding.
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
int main() {
  assert(init("pack/cjtw.bin"));
  const pair<string, string> samples[] = {
      {"mfmwvcybbrcijwj", "不要錯過公車"},
      {"hqihapinjndmfamyo", "我的名字不是"},
      {"hqioanqmnhbutginotu", "我們打算去登山"},
      {"yymrocshebrrwjfbrjdjmmuihs", "這份清單尚未完成"},
      {"hqigrmhergi", "我走路去"}};
  for (const auto &[key, phrase] : samples) {
    string full;
    for (size_t i = 0; i < phrase.size(); i += 3)
      full += bridge::roots.at(phrase.substr(i, 3)).code;
    assert(full.size() == key.size() + 2);
    bool adjacent = false;
    for (size_t i = 0; i + 2 <= full.size(); ++i)
      adjacent |= full.substr(0, i) + full.substr(i + 2) == key;
    assert(adjacent);
    for (size_t i = 1; i < key.size(); ++i)
      decode(key.substr(0, i));
    auto result = decode(key);
    assert(result.find(phrase + " ") != string::npos);
#ifdef CJ_MLM
    if (masked::modelLoaded())
      assert(result.find(phrase + " ") == 0);
#endif
    decode(full);
    assert(decode(key) == result);
  }
  assert(decode("hqi").find("我 ") == 0);
}
