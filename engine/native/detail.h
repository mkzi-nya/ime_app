static array<float, 32> detail(const string &keys, const string &word) {
  array<float, 32> info{};
  string code;
  vector<size_t> bounds{0};
  for (size_t pos = 0; pos < word.size(); pos += 3) {
    auto root = codeById[id(word, pos)];
    if (!root)
      return info;
    code += *root;
    bounds.push_back(code.size());
  }
  size_t common = min(code.size(), keys.size()), left = 0, right = 0;
  while (left < common && keys[left] == code[left])
    ++left;
  while (left + right < common &&
         keys[keys.size() - 1 - right] == code[code.size() - 1 - right])
    ++right;
  info[0] = left == common && keys.size() == code.size();
  info[1] = min(size_t(8), left);
  info[2] = min(size_t(8), right);
  info[3] = left == 0;
  info[4] = right == 0;
  info[5] = binary_search(bounds.begin(), bounds.end(), left);
  info[6] = binary_search(bounds.begin(), bounds.end(), code.size() - right);
  info[7] = min(size_t(8), code.size() - left - right);
  info[8] = min(size_t(8), keys.size() - left - right);
  info[9] = code.size() == keys.size() && common - left - right == 2 &&
            keys[left] == code[left + 1] && keys[left + 1] == code[left];
  info[10] = keys.size() == code.size() + 1 && left + right == common && left &&
             keys[left] == keys[left - 1];
  info[11] = code.size() == keys.size() + 1 && left + right == common && left &&
             code[left] == code[left - 1];
  int mismatch = 0, roots = 0, entire = 0;
  if (code.size() == keys.size()) {
    for (size_t index = 1; index < bounds.size(); index++) {
      int bad = 0;
      for (size_t pos = bounds[index - 1]; pos < bounds[index]; pos++) {
        if (code[pos] == keys[pos])
          continue;
        ++bad;
        auto typed = static_cast<unsigned char>(keys[pos]);
        auto intended = static_cast<unsigned char>(code[pos]);
        if (typed >= 128 || intended >= 128)
          return {};
        int cost = penalty[typed][intended];
        info[12] += cost == 490;
        info[13] += cost == 730;
        info[14] += cost == 980;
      }
      if (!bad)
        continue;
      ++roots;
      mismatch += bad;
      entire += bad == bounds[index] - bounds[index - 1];
      info[15] += index == 1 || index + 1 == bounds.size();
    }
  }
  info[16] = roots;
  info[17] = entire;
  info[18] = entire == 1 && roots == 1;
  info[19] = mismatch == 2 && roots == 2;
  info[20] = mismatch == 2 && roots == 1;
  info[21] = motorEvidence(keys, word);
  int changed = 0;
  for (size_t index = 1; index < bounds.size(); index++) {
    if (bounds[index] <= left || bounds[index - 1] >= code.size() - right)
      continue;
    ++changed;
    int pos = (index - 1) * 3;
    auto center = id(word, pos);
    auto before = pos ? id(word, pos - 3) : 0;
    auto after = pos + 3 < word.size() ? id(word, pos + 3) : 0;
    int prior = before ? weight(before, center) : 0;
    int next = after ? weight(center, after) : 0;
    info[22] += max(prior, next) / 200.f;
    info[23] += min(prior, next) / 200.f;
    info[24] += prior == 0 && next == 0;
    info[25] += bounds[index] - bounds[index - 1] == 1;
    info[26] += !windowModel.ids[center];
    if (before && after) {
      info[27] += spoken(before, center, after) > 0;
      info[28] += weight(before, center, after) > 0;
      info[29] += spoken(before, center) > 0 && spoken(center, after) > 0;
    }
  }
  info[30] = changed;
  info[31] = changed == 1;
  return info;
}
