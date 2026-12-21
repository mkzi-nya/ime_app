struct WindowModel {
  vector<Id> chars;
  uint16_t ids[65536] = {};
  vector<float> data;
  vector<unsigned> byLen[6];
  int radius = 4;
  int embedding = 48;
  int hiddenWidth = 128;
  bool residual = false;
  void load(const string &file) {
    ifstream in(file, ios::binary);
    char tag[8];
    if (!in.read(tag, 8) ||
        (memcmp(tag, "CJWIN001", 8) && memcmp(tag, "CJWIN002", 8))) return;
    unsigned n;
    if (!in.read((char *)&n, 4) || n < 4 || n > 8192) return;
    bool wide = !memcmp(tag, "CJWIN002", 8);
    radius = wide ? 6 : 4; embedding = wide ? 64 : 48;
    hiddenWidth = wide ? 256 : 128; residual = wide;
    chars.resize(n);
    if (!in.read((char *)chars.data(), n * 2)) return;
    size_t input = 2 * radius * embedding;
    size_t floats = n * embedding + input * hiddenWidth + hiddenWidth +
                    (wide ? hiddenWidth * hiddenWidth + hiddenWidth : 0) +
                    n * hiddenWidth + n;
    data.resize(floats);
    if (!in.read((char *)data.data(), data.size() * 4)) { data.clear(); return; }
    if (in.peek() != EOF || any_of(data.begin(), data.end(), [](float x) {
          return !isfinite(x) || abs(x) > 100;
        })) { data.clear(); return; }
    for (unsigned i = 3; i < n; ++i) {
      auto c = chars[i];
      if (!c || ids[c]) { data.clear(); return; }
      ids[c] = i;
      if (codeById[c] && codeById[c]->size() <= 5)
        byLen[codeById[c]->size()].push_back(i);
    }
  }
  vector<float> infer(const string &word, int at, int len) const {
    if (data.empty() || len < 0 || len >= 6) return {};
    float x[768], hidden[256], second[256];
    int n = chars.size(), input = 2 * radius * embedding;
    auto proj = data.data() + n * embedding;
    auto bias = proj + input * hiddenWidth;
    auto block = bias + hiddenWidth;
    auto blockBias = block + (residual ? hiddenWidth * hiddenWidth : 0);
    auto out = blockBias + (residual ? hiddenWidth : 0);
    auto ob = out + n * hiddenWidth;
    for (int i = 0; i < 2 * radius; ++i) {
      int j = at + 3 * (i < radius ? i - radius : i - radius + 1);
      int k = j < 0 ? 1 : j >= int(word.size()) ? 2 : ids[id(word, j)];
      memcpy(x + i * embedding, data.data() + k * embedding,
             embedding * sizeof(float));
    }
    auto dot = [](const float *a, const float *b, int width) {
      float acc[8] = {};
      for (int i = 0; i < width; i += 8)
        for (int j = 0; j < 8; ++j) acc[j] += a[i + j] * b[i + j];
      float sum = 0; for (auto t : acc) sum += t; return sum;
    };
    for (int i = 0; i < hiddenWidth; ++i)
      hidden[i] = max(0.f, bias[i] + dot(proj + i * input, x, input));
    if (residual) for (int i = 0; i < hiddenWidth; ++i)
      second[i] = max(0.f, hidden[i] + blockBias[i] +
                                dot(block + i * hiddenWidth, hidden, hiddenWidth));
    else memcpy(second, hidden, hiddenWidth * sizeof(float));
    vector<float> scores(n, -7);
    for (auto t : byLen[len]) scores[t] = ob[t] + dot(out + t * hiddenWidth, second, hiddenWidth);
    return scores;
  }
};
static WindowModel windowModel2;
static float windowBlendAlpha() { return 0.0f; }
static WindowModel windowModel;
