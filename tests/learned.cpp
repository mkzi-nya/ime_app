// Compile with -std=c++17 and run from build/.
#define CLI
#define main decoder_main
#include "../engine/native/engine.cpp"
#undef main
#include <cassert>
int main() {
  assert(init("pack/cjtw.bin"));
  personal["hqigrtrtgnovnf"] = "我喜歡妳";
  assert(decode("hqizzzztgnovnf").find("我喜歡妳") != string::npos);
  vector<Path> out;
  context::learned("hqizzzztgnovnf", 14, out);
  assert(out.size() == 1 && out[0].text == "我喜歡妳");
  out.clear();
  context::learned("hqizzzztgnoaaa", 14, out);
  assert(out.empty());
}
