// Layout from scripts/context.py. Hash collisions are checked against both
// exact flanks. A damaged character must consume input, never predict ahead.
namespace context {
static const uint32_t *slots;
static const unsigned char *dataStart;
static size_t bytes;
static unsigned mask;
static void load(string file) {
  auto slash = file.find_last_of('/');
  file = file.substr(0, slash + 1) + "cjtw.ctx";
  int fd = open(file.c_str(), O_RDONLY);
  if (fd < 0)
    return;
  struct stat st;
  if (fstat(fd, &st) || st.st_size < 9) {
    close(fd);
    return;
  }
  auto p = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (p == MAP_FAILED)
    return;
  auto header = static_cast<const uint32_t *>(p);
  size_t n = *header;
  if (!n || (n & (n - 1)) || 4 * (n + 1) >= st.st_size) {
    munmap(p, st.st_size);
    return;
  }
  slots = header + 1;
  mask = n - 1;
  dataStart = reinterpret_cast<const unsigned char *>(slots + n);
  bytes = st.st_size - 4 * (n + 1);
}
static uint32_t extend(uint32_t h, char c) { return (h ^ c) * 16777619u; }
static void recover(const string &s, int end, vector<Path> &out) {
  if (!slots || end < 5)
    return;
  uint32_t suffix = 2166136261u;
  for (int r = 0; r <= 12 && r <= end - 2; r++) {
    if (r)
      suffix = extend(suffix, s[end - r]);
    for (int gap = 1; gap <= 5 && gap < end - r; gap++) {
      int mid = end - r - gap;
      uint32_t hash = extend(suffix, '.');
      for (int l = 0; l <= 12 && l <= mid; l++) {
        int start = mid - l;
        if (l)
          hash = extend(hash, s[start]);
        bool edge = !l || !r;
        if (edge && (gap < 2 || l + r < 5 || (!l && !start)))
          continue;
        if (l + r < 4 || dp[start].empty())
          continue;
        for (unsigned k = hash & mask, probes = 0; slots[k] && probes < 64;
             k = (k + 1) & mask, probes++) {
          size_t off = slots[k];
          if (off + 9 >= bytes)
            continue;
          auto p = dataStart + off;
          uint32_t h;
          memcpy(&h, p, 4);
          if (h != hash || p[6] != l || p[7] != r)
            continue;
          int n = p[8];
          if (off + 9 + l + r + n >= bytes)
            continue;
          const char *left = (const char *)p + 9, *right = left + l,
                     *code = right + r, *word = code + n;
          if (memcmp(left, s.data() + start, l) ||
              memcmp(right, s.data() + end - r, r))
            continue;
          if (n == gap && !memcmp(code, s.data() + mid, gap))
            continue;
          auto stop =
              (const char *)memchr(word, 0, bytes - off - 9 - l - r - n);
          if (!stop)
            continue;
          int16_t weight;
          memcpy(&weight, p + 4, 2);
          int chars = (stop - word) / 3;
          int cost = (edge ? 1600 : 1190) + abs(n - gap) * 235 +
                     max(0, 6 - l - r) * 95;
          if (start == 0 && !edge && gap != n)
            cost += 40;
          int score = weight - cost + min(480, (chars - 2) * 134);
          for (auto &prev : dp[start]) {
            if (prev.errors + 2 > 1 + end / 4)
              continue;
            out.push_back(
                {prev.score + score, prev.errors + 2, prev.text + word, true});
          }
        }
      }
    }
  }
}

// The selection log contains the full code but no explicit character
// boundaries. Require two exact flanks and limit the uncertain stretch to one
// character.
static void learned(const string &s, int end, vector<Path> &out) {
  if (end < 10)
    return;
  for (auto &entry : personal) {
    const auto &key = entry.first;
    int n = key.size();
    if (n < 10 || n > end + 4 || entry.second.size() < 12 ||
        s.compare(end - 3, 3, key, n - 3, 3) != 0)
      continue;
    int right = 3;
    while (right < min(end, n) && s[end - right - 1] == key[n - right - 1])
      right++;
    if (right == n)
      continue; // Already covered by the exact personal lookup.
    int best = -1000000, at = -1;
    for (int length = max(10, n - 4); length <= min(n + 4, end); length++) {
      int start = end - length;
      if (dp[start].empty())
        continue;
      int left = 0;
      while (left < min(length, n) && s[start + left] == key[left])
        left++;
      if (left < 3)
        continue;
      // A clean insertion between two intact flanks is new content.
      if (length >= n + 2 && left + right >= n)
        continue;
      int known = min(left + right, min(length, n) - 1);
      int uncertain = max(length, n) - known;
      if (known < 8 || uncertain > 5 || known < 2 * uncertain)
        continue;
      int score =
          dp[start][0].score - 1550 - 70 * uncertain - 100 * abs(length - n);
      if (score > best) {
        best = score;
        at = start;
      }
    }
    if (at >= 0) {
      auto &prev = dp[at][0];
      if (prev.errors + 2 <= 1 + end / 4)
        out.push_back({best, prev.errors + 2, prev.text + entry.second, true});
    }
  }
}
} // namespace context
