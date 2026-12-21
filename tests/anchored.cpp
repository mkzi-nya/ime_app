// From build/mainland, use the local model test flags in mac_continuous.sh.
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
int main() {
  assert(init("pack/cjtw.bin"));
  const string phrase = "我不知道該怎麼辦";
  string key;
  vector<int> ids{101};
  for (size_t i = 0; i < phrase.size(); i += 3) {
    key += bridge::roots.at(phrase.substr(i, 3)).code;
    ids.push_back(1000 + i);
  }
  ids.push_back(102);
  vector<masked::Query> batch;
  auto locate = [&](string s) {
    return bridge::locateGap(s, phrase, ids, batch);
  };
  assert(locate(key).row < 0);
  auto damaged = key;
  size_t start = bridge::roots.at("我").code.size();
  damaged[start] = 'x';
  damaged[start + 1] = 'z';
  auto match = locate(damaged);
  auto flanks = bridge::matchFlanks(damaged, "我一直知道該怎麼辦");
  assert(flanks.at == 3 &&
         flanks.width == int(bridge::roots.at("不").code.size()));
  assert(flanks.phrase.substr(6) == "知道該怎麼辦");
  assert(bridge::matchFlanks(key, phrase).phrase.empty());
  assert(bridge::matchFlanks("z" + key, phrase).phrase.empty());
  assert(match.row == 0 && match.at == 3 && !match.split);
  assert(locate(damaged).row == 0 && batch.size() == 1);
  damaged[0] = 'z';
  assert(locate(damaged).row < 0);
  assert(locate(key + "z").row < 0);
  batch.assign(12, {vector<int>(20, 101), 3});
  damaged[0] = key[0];
  assert(locate(damaged).row < 0);
  assert(decode("ymimnormavonfyrcruhapijllnpqmbkbvfgrwdnnrsqf")
             .find("上次跟你說的事情有結果了嗎 ") == 0);
  assert(decode("xyrcr").find("説 ") == 0);
  assert(decode("yrcru").find("說 ") == 0);
}
