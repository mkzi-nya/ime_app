#include <sstream>
#define CJ_COLLECT_DETAIL
#define CLI
#define main oldmain
#include "../engine/native/engine.cpp"
#undef main

int main(int argc, char **argv) {
  if (argc != 2)
    return 1;
  ofstream features(argv[1], ios::binary);
  if (!init("pack/cjtw.bin"))
    return 1;
  bridge::WindowCache cache;
  string key;
  while (cin >> key) {
    string line = decode(key);
    replace(line.begin(), line.end(), '\n', '|');
    cout << key << " " << line << '\n';
    replace(line.begin(), line.end(), '|', ' ');
    istringstream input(line);

    Path path;
    float data[10][88] = {};
    for (int index = 0;
         index < 10 && input >> path.text >> path.score >> path.errors;
         index++) {
      if (path.text.size() % 3)
        continue;
      auto row = bridge::sentenceEvidence(key, path, index, cache);
      auto extra = bridge::detail(key, path.text);
      copy(row.begin(), row.end(), data[index]);
      copy(extra.begin(), extra.end(), data[index] + 56);
    }
    features.write(reinterpret_cast<const char *>(data), sizeof(data));
    if (!features)
      return 2;
  }
}
