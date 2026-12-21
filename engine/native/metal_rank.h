// The same packed parameters as the CPU implementation, cached as FP16.
namespace mx = mlx::core;
static vector<float> metalInfer(const vector<Query> &queries) {
  static vector<mx::array> weights;
  if (weights.empty()) {
    vector<mx::array> w;
#ifdef CJ_LARGE
    auto p = reinterpret_cast<const uint16_t *>(embedding);
#else
    auto p = embedding;
#endif
    auto push = [&](int n, int m = 1) {
#ifdef CJ_LARGE
      w.emplace_back((void *)p, m == 1 ? mx::Shape{n} : mx::Shape{n, m},
                     mx::float16, [](void *) {});
#else
      auto a =
          mx::array(p, m == 1 ? mx::Shape{n} : mx::Shape{n, m}, mx::float32);
      w.push_back(mx::astype(a, mx::float16));
#endif
      p += n * m;
    };
    push(V, D);
    push(40, D);
    push(D);
    push(D);
    for (int l = 0; l < layers; l++) {
      push(3 * D, D);
      push(3 * D);
      push(D, D);
      push(D);
      push(D);
      push(D);
      push(4 * D, D);
      push(4 * D);
      push(D, 4 * D);
      push(D);
      push(D);
      push(D);
    }
    push(D, D);
    push(D);
    push(D);
    push(D);
    push(V);
    mx::eval(w);
    weights = std::move(w);
  }
  int b = queries.size(), len = 0;
  for (auto &q : queries)
    len = max(len, int(q.ids.size()));
  vector<int> ids(b * len), pos(len), indices(b);
  vector<float> mask(b * len, -10000.f);
  for (int i = 0; i < len; i++)
    pos[i] = i;
  for (int i = 0; i < b; i++) {
    auto &q = queries[i];
    for (int j = 0; j < q.ids.size(); j++) {
      ids[i * len + j] = j == q.mask ? 103 : q.ids[j];
      mask[i * len + j] = 0;
    }
    indices[i] = i * len + q.mask;
  }
  int offset = 2;
  auto norm = [&](const mx::array &x) {
    int i = offset;
    offset += 2;
    return mx::fast::layer_norm(x, weights[i], weights[i + 1], 1e-6f);
  };
  auto linear = [&](const mx::array &x) {
    int i = offset;
    offset += 2;
    return mx::addmm(weights[i + 1], x, mx::transpose(weights[i]));
  };
  auto gelu = [](const mx::array &x) {
    return x * mx::array(.5f, mx::float16) *
           (mx::array(1.f, mx::float16) +
            mx::erf(x * mx::array(.70710678f, mx::float16)));
  };
  auto x = norm(mx::take(weights[0], mx::array(ids.data(), {b, len}), 0) +
                mx::take(weights[1], mx::array(pos.data(), {len}), 0));
  auto bias = mx::astype(mx::array(mask.data(), {b, 1, 1, len}), mx::float16);
  auto select = mx::array(indices.data(), {b});
  for (int l = 0; l < layers; l++) {
    auto parts = mx::split(linear(x), 3, -1);
    for (auto &a : parts)
      a = mx::transpose(mx::reshape(a, {b, len, H, K}), {0, 2, 1, 3});
    auto a = mx::fast::scaled_dot_product_attention(parts[0], parts[1],
                                                    parts[2], .125f, "", bias);
    a = mx::reshape(mx::transpose(a, {0, 2, 1, 3}), {b, len, D});
    if (l + 1 == layers) {
      x = mx::take(mx::reshape(x, {-1, D}), select, 0);
      a = mx::take(mx::reshape(a, {-1, D}), select, 0);
    }
    auto att = linear(a);
    x = norm(x + att);
    auto hidden = gelu(linear(x));
    auto output = linear(hidden);
    x = norm(x + output);
  }
  auto h = gelu(linear(x));
  h = norm(h);
  auto logits = mx::astype(
      mx::addmm(weights[offset], h, mx::transpose(weights[0])), mx::float32);
  auto result = logits - mx::logsumexp(logits, 1, true);
  mx::eval(result);
  return vector<float>(result.data<float>(), result.data<float>() + b * V);
}
