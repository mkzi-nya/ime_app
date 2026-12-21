#pragma once
// Optional local masked-character inference. Included before the decoder.
#if (defined(__APPLE__) && defined(CJ_MLM)) || defined(CJ_Q8)
#if defined(__APPLE__)
#include <Accelerate/Accelerate.h>
#endif
#include <fstream>
#if !defined(__APPLE__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#ifdef CJ_Q8
#include <cstdint>
#include <sys/types.h>
#endif
#ifdef CJ_QMIX
#include "qmix_loader.h"
#endif
#ifdef CJ_METAL
#include <future>
#include <mlx/mlx.h>
#endif
#if !defined(__APPLE__)
static inline void vDSP_sve(const float *x,int s,float *r,int n){*r=0;for(int i=0;i<n;i++)*r+=x[i*s];}
static inline void vDSP_svesq(const float *x,int s,float *r,int n){*r=0;for(int i=0;i<n;i++)*r+=x[i*s]*x[i*s];}
static inline void vDSP_dotpr(const float *a,int sa,const float *b,int sb,float *r,int n){
#if defined(__ARM_NEON)
  float32x4_t acc=vdupq_n_f32(0); int i=0;
  if(sa==1 && sb==1) for(;i+4<=n;i+=4) acc=vfmaq_f32(acc,vld1q_f32(a+i),vld1q_f32(b+i));
  *r=vaddvq_f32(acc); for(;i<n;i++) *r+=a[i*sa]*b[i*sb];
#else
  *r=0;for(int i=0;i<n;i++)*r+=a[i*sa]*b[i*sb];
#endif
}
#if !defined(__APPLE__) && defined(__ARM_NEON)
static inline float neonDot(const float *a, const float *b, int n) {
  float32x4_t acc = vdupq_n_f32(0); int i = 0;
  for (; i + 4 <= n; i += 4) acc = vfmaq_f32(acc, vld1q_f32(a+i), vld1q_f32(b+i));
  float r = vaddvq_f32(acc);
  for (; i < n; ++i) r += a[i] * b[i];
  return r;
}
#endif
static inline void vDSP_vsadd(const float *x,int sx,const float *c,float *y,int sy,int n){for(int i=0;i<n;i++)y[i*sy]=x[i*sx]+*c;}
static inline void vvexpf(float *y,const float *x,const int *n){for(int i=0;i<*n;i++)y[i]=expf(x[i]);}
static inline void vvtanhf(float *y,const float *x,const int *n){for(int i=0;i<*n;i++)y[i]=tanhf(x[i]);}
#endif
namespace masked {
#ifdef CJ_LARGE
constexpr int D = 768, V = 21128, H = 12, K = 64, layers = 12;
#if defined(CJ_METAL)
constexpr size_t bytes = 203983640;
constexpr const char *filename = "cjtw.fp16", *magic = "CJFP0012";
#else
constexpr size_t bytes = 407836200;
constexpr const char *filename = "cjtw.large", *magic = "CJMLM012";
#endif
#else
constexpr int D = 512, V = 21128, H = 8, K = 64, layers = 4;
constexpr size_t bytes = 95064616;
constexpr const char *filename = "cjtw.mlm", *magic = "CJMLM001";
#endif
static const uint16_t *tokens;
static const float *embedding;
static vector<float> converted;
static size_t inferCallCount = 0;
#ifdef CJ_Q8
// Q8 weights stay compressed. The stream exposes bounded reads for the
// offset-based implementation below and never materializes the full model.
struct Q8Stream {
  int fd = -1;
  void *mapped = MAP_FAILED;
  size_t mappedSize = 0;
  size_t count = 0, block = 0, scaleOffset = 0, dataOffset = 0;
  vector<float> scales;
  vector<int8_t> scratchQ;
  vector<uint16_t> ownedTokens;
  bool open(const string &path) {
    close();
    fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    char header[16];
    uint32_t bs, n;
    struct stat st;
    if (fstat(fd, &st)) return fail();
    mappedSize = st.st_size;
    mapped = mmap(nullptr, mappedSize, PROT_READ, MAP_PRIVATE, fd, 0);
    if (mapped == MAP_FAILED) return fail();
    memcpy(header, mapped, sizeof(header));
    if (memcmp(header, "CJQ80128", 8) != 0 ||
        mappedSize < 16 + 65536 * sizeof(uint16_t)) return fail();
    memcpy(&bs, header + 8, 4); memcpy(&n, header + 12, 4);
    if (!bs || bs > 4096 || !n) return fail();
    block = bs; count = n; scaleOffset = 16 + 65536 * sizeof(uint16_t);
    size_t ns = (count + block - 1) / block;
    scales.resize(ns);
    if (mappedSize < scaleOffset + ns * sizeof(float)) return fail();
    memcpy(scales.data(), static_cast<const char *>(mapped) + scaleOffset,
           ns * sizeof(float));
    dataOffset = scaleOffset + ns * 4;
    if (mappedSize < dataOffset + count) return fail();
    ownedTokens.resize(65536);
    memcpy(ownedTokens.data(), static_cast<const char *>(mapped) + 16,
           ownedTokens.size() * sizeof(uint16_t));
    scratchQ.reserve(512 * 768);
    munmap(mapped, mappedSize); mapped = MAP_FAILED; mappedSize = 0;
    return true;
  }
  bool fail() { close(); return false; }
  void close() {
    if (mapped != MAP_FAILED) { munmap(mapped, mappedSize); mapped = MAP_FAILED; }
    mappedSize = 0;
    if (fd >= 0) { ::close(fd); fd = -1; }
    count = block = scaleOffset = dataOffset = 0;
    scales.clear(); ownedTokens.clear(); scratchQ.clear();
  }
  ~Q8Stream() { close(); }
  size_t read(size_t offset, float *out, size_t n) {
    if (fd < 0 || !out || offset >= count) return 0;
    n = min(n, count - offset);
    scratchQ.resize(n);
    if (::pread(fd, scratchQ.data(), n, dataOffset + offset) != (ssize_t)n) return 0;
    size_t i = 0;
    while (i < n) {
      size_t pos = offset + i;
      size_t blk = pos / block;
      size_t rem = min(n - i, block - (pos - blk * block));
      const float scale = scales[blk];
      const int8_t *src = scratchQ.data() + i;
      float *dst = out + i;
      size_t j = 0;
#if defined(__ARM_NEON)
      const float32x4_t sv = vdupq_n_f32(scale);
      for (; j + 8 <= rem; j += 8) {
        int8x8_t q8v = vld1_s8(src + j);
        int16x8_t q16 = vmovl_s8(q8v);
        int32x4_t lo = vmovl_s16(vget_low_s16(q16));
        int32x4_t hi = vmovl_s16(vget_high_s16(q16));
        vst1q_f32(dst + j, vmulq_f32(vcvtq_f32_s32(lo), sv));
        vst1q_f32(dst + j + 4, vmulq_f32(vcvtq_f32_s32(hi), sv));
      }
#endif
      for (; j < rem; ++j) dst[j] = float(src[j]) * scale;
      i += rem;
    }
    return n;
  }
};
static Q8Stream q8;
static bool q8Loaded = false;
static bool modelLoaded() { return q8Loaded; }
#endif
#ifdef CJ_QMIX
static QMixWeights qmix;
static vector<uint16_t> ownedTokens;
#endif
static float halfValue(uint16_t h) {
  unsigned sign = h >> 15, exp = (h >> 10) & 31, frac = h & 1023, bits;
  if (!exp) {
    if (!frac) bits = sign << 31;
    else {
      exp = 1;
      while (!(frac & 1024)) { frac <<= 1; --exp; }
      bits = (sign << 31) | ((exp + 112) << 23) | ((frac & 1023) << 13);
    }
  } else if (exp == 31) bits = (sign << 31) | 0x7f800000 | (frac << 13);
  else bits = (sign << 31) | ((exp + 112) << 23) | (frac << 13);
  float value;
  memcpy(&value, &bits, sizeof value);
  return value;
}
#ifdef CJ_METAL
static void prepare();
#endif
static void load(const string &file) {
  if (embedding
#ifdef CJ_Q8
      || q8Loaded
#endif
  )
    return;
#ifdef CJ_Q8
  {
    const string path = file.substr(0, file.find_last_of('/') + 1) + "cjtw.q8";
    if (q8.open(path) && *max_element(q8.ownedTokens.begin(), q8.ownedTokens.end()) < V) {
      tokens = q8.ownedTokens.data();
      q8Loaded = true;
      return;
    }
    q8.close();
  }
#endif
#ifdef CJ_QMIX
  {
    const string path = file.substr(0, file.find_last_of('/') + 1) + "cjtw.qmix";
    if (qmix.load(path.c_str())) {
      ifstream in(path, ios::binary);
      char magic[8];
      uint32_t block, first, second, aS, aQ, bS, bQ;
      if (in.read(magic, 8) && in.read(reinterpret_cast<char *>(&block), 4) &&
          in.read(reinterpret_cast<char *>(&first), 4) &&
          in.read(reinterpret_cast<char *>(&second), 4) &&
          in.read(reinterpret_cast<char *>(&aS), 4) &&
          in.read(reinterpret_cast<char *>(&aQ), 4) &&
          in.read(reinterpret_cast<char *>(&bS), 4) &&
          in.read(reinterpret_cast<char *>(&bQ), 4)) {
        ownedTokens.resize(65536);
        in.read(reinterpret_cast<char *>(ownedTokens.data()), 65536 * 2);
        if (in && *max_element(ownedTokens.begin(), ownedTokens.end()) < V) {
          tokens = ownedTokens.data();
          converted.resize(qmix.size());
          if (qmix.decode(converted.data(), 0, converted.size()) == converted.size()) {
            embedding = converted.data();
            return;
          }
        }
      }
      qmix = QMixWeights();
      ownedTokens.clear();
    }
  }
#endif
  int fd = open((file.substr(0, file.find_last_of('/') + 1) + filename).c_str(),
                O_RDONLY);
  if (fd < 0)
    return;
  struct stat st;
  bool packed = !fstat(fd, &st) &&
      st.st_size == 8 + 65536 * 2 + (bytes - 8 - 65536 * 2) / 2;
  if (!fstat(fd, &st) && (st.st_size == bytes || packed)) {
    auto mem = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (mem != MAP_FAILED) {
      auto table = reinterpret_cast<const uint16_t *>(
          static_cast<const char *>(mem) + 8);
      if ((!packed && !memcmp(mem, magic, 8) ||
           packed && !memcmp(mem, "CJFP0004", 8)) &&
          *max_element(table, table + 65536) < V) {
        tokens = table;
        if (packed) {
          auto source = reinterpret_cast<const uint16_t *>(tokens + 65536);
          size_t count = (st.st_size - 8 - 65536 * 2) / 2;
          converted.resize(count);
          for (size_t i = 0; i < count; ++i) converted[i] = halfValue(source[i]);
          embedding = converted.data();
        } else embedding = (const float *)(tokens + 65536);
      } else
        munmap(mem, st.st_size);
    }
  }
  close(fd);
#ifdef CJ_METAL
  if (embedding) {
    try {
      prepare();
    } catch (const std::exception &) {
      embedding = nullptr;
    }
  }
#endif
}
static void mat(int n, int d, int k, const float *x, const float *w, float *y) {
#if defined(CJ_Q8)
  for (int i=0;i<n;i++) for (int j=0;j<k;j++) { float s=0; for(int t=0;t<d;t++) s+=x[i*d+t]*w[j*d+t]; y[i*k+j]=s; }
#else
  cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, k, d, 1, x, d, w, d,
              0, y, k);
#endif
}
static void norm(float *x, int n, const float *&p) {
  for (int i = 0; i < n; i++, x += D) {
    float sum = 0, sq = 0;
    vDSP_sve(x, 1, &sum, D);
    vDSP_svesq(x, 1, &sq, D);
    float mean = sum / D,
          inv = 1.f / sqrtf(max(0.f, sq / D - mean * mean) + 1e-6f);
    for (int j = 0; j < D; j++)
      x[j] = (x[j] - mean) * inv * p[j] + p[D + j];
  }
  p += 2 * D;
}
static void dense(const float *x, float *y, int n, int d, int k,
                  const float *&p, bool gelu = false) {
  mat(n, d, k, x, p, y);
  p += d * k;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < k; j++)
      y[i * k + j] += p[j];
  p += k;
  if (gelu) {
    int count = n * k;
    vector<float> temp(count);
    for (int j = 0; j < count; j++)
      temp[j] = y[j] * (.79788456f + .03567741f * y[j] * y[j]);
    vvtanhf(temp.data(), temp.data(), &count);
    for (int j = 0; j < count; j++)
      y[j] *= .5f * (1 + temp[j]);
  }
}
struct Query {
  vector<int> ids;
  int mask;
};
#ifdef CJ_METAL
#include "metal_rank.h"
static shared_future<bool> ready;
static void prepare() {
  // Initialize MLX and the cached weight arrays before registering the
  // shutdown barrier. Otherwise static destruction can race the first use.
  metalInfer({{vector<int>(14, 101), 4}});
  if (std::atexit([] {
        if (ready.valid())
          ready.wait();
      }) != 0) {
    embedding = nullptr;
    return;
  }
  ready = async(launch::async, []() {
            try {
              for (int n : {4, 12}) {
                vector<Query> probes(n, {vector<int>(14, 101), 4});
                metalInfer(probes);
              }
              return true;
            } catch (const exception &) {
              return false;
            }
          }).share();
}
#endif
#ifdef CJ_Q8
static bool q8Read(size_t &offset, float *out, size_t n) {
  size_t got = q8.read(offset, out, n);
  if (got != n) return false;
  offset += n;
  return true;
}
static bool q8Norm(float *x, int n, size_t &p) {
  static thread_local vector<float> affine(2 * D);
  if (!q8Read(p, affine.data(), affine.size())) return false;
  for (int i = 0; i < n; i++, x += D) {
    float sum = 0, sq = 0;
    vDSP_sve(x, 1, &sum, D); vDSP_svesq(x, 1, &sq, D);
    float mean = sum / D;
    float inv = 1.f / sqrtf(max(0.f, sq / D - mean * mean) + 1e-6f);
    for (int j = 0; j < D; j++)
      x[j] = (x[j] - mean) * inv * affine[j] + affine[D + j];
  }
  return true;
}
#if defined(__ARM_NEON) && !defined(__APPLE__)
static inline void q8MatmulNeon(const float *x, const float *w, float *y,
                                int n, int d, int width, int ldy) {
  int i = 0;
  for (; i + 4 <= n; i += 4) {
    const float *x0 = x + size_t(i + 0) * d;
    const float *x1 = x + size_t(i + 1) * d;
    const float *x2 = x + size_t(i + 2) * d;
    const float *x3 = x + size_t(i + 3) * d;
    for (int j = 0; j < width; ++j) {
      const float *wj = w + size_t(j) * d;
      float32x4_t a0 = vdupq_n_f32(0), a1 = vdupq_n_f32(0);
      float32x4_t a2 = vdupq_n_f32(0), a3 = vdupq_n_f32(0);
      int t = 0;
      for (; t + 4 <= d; t += 4) {
        float32x4_t wv = vld1q_f32(wj + t);
        a0 = vfmaq_f32(a0, vld1q_f32(x0 + t), wv);
        a1 = vfmaq_f32(a1, vld1q_f32(x1 + t), wv);
        a2 = vfmaq_f32(a2, vld1q_f32(x2 + t), wv);
        a3 = vfmaq_f32(a3, vld1q_f32(x3 + t), wv);
      }
      float s0 = vaddvq_f32(a0), s1 = vaddvq_f32(a1);
      float s2 = vaddvq_f32(a2), s3 = vaddvq_f32(a3);
      for (; t < d; ++t) {
        float wt = wj[t];
        s0 += x0[t] * wt; s1 += x1[t] * wt;
        s2 += x2[t] * wt; s3 += x3[t] * wt;
      }
      y[size_t(i + 0) * ldy + j] = s0;
      y[size_t(i + 1) * ldy + j] = s1;
      y[size_t(i + 2) * ldy + j] = s2;
      y[size_t(i + 3) * ldy + j] = s3;
    }
  }
  for (; i + 2 <= n; i += 2) {
    const float *x0 = x + size_t(i + 0) * d;
    const float *x1 = x + size_t(i + 1) * d;
    for (int j = 0; j < width; ++j) {
      const float *wj = w + size_t(j) * d;
      float32x4_t a0 = vdupq_n_f32(0), a1 = vdupq_n_f32(0);
      int t = 0;
      for (; t + 4 <= d; t += 4) {
        float32x4_t wv = vld1q_f32(wj + t);
        a0 = vfmaq_f32(a0, vld1q_f32(x0 + t), wv);
        a1 = vfmaq_f32(a1, vld1q_f32(x1 + t), wv);
      }
      float s0 = vaddvq_f32(a0), s1 = vaddvq_f32(a1);
      for (; t < d; ++t) { float wt = wj[t]; s0 += x0[t] * wt; s1 += x1[t] * wt; }
      y[size_t(i + 0) * ldy + j] = s0;
      y[size_t(i + 1) * ldy + j] = s1;
    }
  }
  for (; i < n; ++i) {
    const float *x0 = x + size_t(i) * d;
    for (int j = 0; j < width; ++j)
      y[size_t(i) * ldy + j] = neonDot(x0, w + size_t(j) * d, d);
  }
}
#endif
static bool q8Dense(const float *x, float *y, int n, int d, int k,
                    size_t &p, bool gelu = false) {
  constexpr int chunk = 512;
  static thread_local vector<float> weights, bias, temp;
  weights.resize(size_t(chunk) * d); bias.resize(k);
  size_t weightStart = p;
  for (int first = 0; first < k; first += chunk) {
    int width = min(chunk, k - first);
    if (!q8.read(weightStart + size_t(first) * d, weights.data(), size_t(width) * d))
      return false;
    #if defined(__APPLE__)
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, width, d,
                1.0f, x, d, weights.data(), d, 0.0f, y + first, k);
    #elif defined(__ARM_NEON)
    q8MatmulNeon(x, weights.data(), y + first, n, d, width, k);
    #else
    for (int i = 0; i < n; i++) {
      const float *xi = x + size_t(i) * d;
      for (int j = 0; j < width; j++) {
        float sum = 0;
        vDSP_dotpr(xi, 1, weights.data() + size_t(j) * d, 1, &sum, d);
        y[size_t(i) * k + first + j] = sum;
      }
    }
    #endif
  }
  p += size_t(d) * k;
  if (!q8Read(p, bias.data(), k)) return false;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < k; j++) y[size_t(i) * k + j] += bias[j];
  if (gelu) {
    int count = n * k;
    temp.resize(min(count, 512));
    for (int first = 0; first < count; first += temp.size()) {
      int width = min<int>(temp.size(), count - first);
      for (int j = 0; j < width; j++)
        temp[j] = y[first + j] * (.79788456f + .03567741f * y[first + j] * y[first + j]);
      vvtanhf(temp.data(), temp.data(), &width);
      for (int j = 0; j < width; j++) y[first + j] *= .5f * (1 + temp[j]);
    }
  }
  return true;
}
static bool q8LmHead(const float *x, float *out, int b, size_t p) {
  constexpr int chunk = 512;
  static thread_local vector<float> weights, bias, scratch;
  weights.resize(size_t(chunk) * D); bias.resize(V); scratch.resize(V);
  for (int first = 0; first < V; first += chunk) {
    int width = min(chunk, V - first);
    if (!q8.read(size_t(first) * D, weights.data(), size_t(width) * D)) return false;
    #if defined(__APPLE__)
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, b, width, D,
                1.0f, x, D, weights.data(), D, 0.0f, out + first, V);
    #elif defined(__ARM_NEON)
    q8MatmulNeon(x, weights.data(), out + first, b, D, width, V);
    #else
    for (int i = 0; i < b; i++) {
      const float *xi = x + size_t(i) * D;
      float *ri = out + size_t(i) * V + first;
      for (int j = 0; j < width; j++) {
        float sum = 0;
        vDSP_dotpr(xi, 1, weights.data() + size_t(j) * D, 1, &sum, D);
        ri[j] = sum;
      }
    }
    #endif
  }
  if (q8.read(p, bias.data(), V) != (size_t)V) return false;
  for (int i = 0; i < b; i++) {
    float *r = out + size_t(i) * V;
    for (int j = 0; j < V; j++) r[j] += bias[j];
    float peak = *max_element(r, r + V), sum = 0, minusPeak = -peak;
    vDSP_vsadd(r, 1, &minusPeak, scratch.data(), 1, V);
    vvexpf(scratch.data(), scratch.data(), &V);
    vDSP_sve(scratch.data(), 1, &sum, V);
    float normalizer = peak + logf(sum);
    for (int j = 0; j < V; j++) r[j] -= normalizer;
  }
  return true;
}
static vector<float> inferQ8(const vector<Query> &queries) {
  ++inferCallCount;
  int b = queries.size(), n = 0;
  for (auto &q : queries) {
    if (q.ids.size() > 40 || q.mask < 0 || q.mask >= (int)q.ids.size()) return {};
    n += q.ids.size();
  }
  if (!b || n > 1600 || !q8Loaded) return {};
  vector<float> x(size_t(n) * D), y(size_t(n) * D), z(size_t(n) * 4 * D), out(size_t(b) * V);
  size_t p = 0;
  int row = 0;
  vector<float> e(D), pos(D);
  for (auto &q : queries) {
    for (int i = 0; i < (int)q.ids.size(); i++) {
      if (!q8.read(size_t(i == q.mask ? 103 : q.ids[i]) * D, e.data(), D) ||
          !q8.read(size_t(V + i) * D, pos.data(), D)) return {};
      copy_n(e.data(), D, x.data() + size_t(row) * D);
      for (int j = 0; j < D; j++) x[size_t(row) * D + j] += pos[j];
      row++;
    }
  }
  p = size_t(V + 40) * D;
  if (!q8Norm(x.data(), n, p)) return {};
  for (int layer = 0; layer < layers; layer++) {
    if (!q8Dense(x.data(), z.data(), n, D, 3 * D, p)) return {};
    row = 0;
    for (auto &q : queries) {
      int len = q.ids.size();
      for (int i = (layer == layers - 1 ? q.mask : 0);
           i < (layer == layers - 1 ? q.mask + 1 : len); i++)
        for (int h = 0; h < H; h++) {
          float scores[40], peak = -1e30f;
          auto base = z.data() + size_t(row) * 3 * D + h * K;
          auto a = base + i * 3 * D;
          for (int j = 0; j < len; j++) {
            float dot;
            vDSP_dotpr(a, 1, base + j * 3 * D + D, 1, &dot, K);
            scores[j] = dot * .125f; peak = max(peak, scores[j]);
          }
          float sum = 0;
          for (int j = 0; j < len; j++) sum += scores[j] = expf(scores[j] - peak);
          auto dest = y.data() + size_t(row + i) * D + h * K;
          fill(dest, dest + K, 0);
          for (int j = 0; j < len; j++) {
            float scale = scores[j] / sum;
            auto values = base + j * 3 * D + 2 * D;
            for (int k = 0; k < K; k++) dest[k] += scale * values[k];
          }
        }
      row += len;
    }
    if (layer == layers - 1) {
      row = 0;
      for (int i = 0; i < b; i++) {
        int at = row + queries[i].mask;
        if (at != i) {
          copy_n(x.data() + size_t(at) * D, D, x.data() + size_t(i) * D);
          copy_n(y.data() + size_t(at) * D, D, y.data() + size_t(i) * D);
        }
        row += queries[i].ids.size();
      }
      n = b;
    }
    if (!q8Dense(y.data(), z.data(), n, D, D, p)) return {};
    for (int i = 0; i < n * D; i++) x[i] += z[i];
    if (!q8Norm(x.data(), n, p)) return {};
    if (!q8Dense(x.data(), z.data(), n, D, 4 * D, p, true)) return {};
    if (!q8Dense(z.data(), y.data(), n, 4 * D, D, p)) return {};
    for (int i = 0; i < n * D; i++) x[i] += y[i];
    if (!q8Norm(x.data(), n, p)) return {};
  }
  if (!q8Dense(x.data(), y.data(), b, D, D, p, true) || !q8Norm(y.data(), b, p) ||
      !q8LmHead(y.data(), out.data(), b, p)) return {};
  return out;
}
#else
static bool modelLoaded() { return embedding != nullptr; }
#endif
static vector<float> infer(const vector<Query> &queries) {
  ++inferCallCount;
  int b = queries.size(), n = 0;
  for (auto &q : queries) {
    if (q.ids.size() > 40 || q.mask < 0 || q.mask >= q.ids.size())
      return {};
    n += q.ids.size();
  }
  if (!b || n > 1600)
    return {};
#ifdef CJ_METAL
#if !defined(CLI) || defined(MEASURE_STARTUP)
  if (!ready.valid() ||
      ready.wait_for(chrono::seconds(0)) != future_status::ready)
    return {};
#endif
  if (!ready.get())
    return {};
  static bool available = true;
  if (available) {
    try {
      return metalInfer(queries);
    } catch (const std::exception &) {
      available = false;
    }
  }
#endif
#if defined(CJ_METAL) && defined(CJ_LARGE)
  return {};
#else
#ifdef CJ_Q8
  return inferQ8(queries);
#else
  vector<float> x(n * D), y(n * D), z(n * 4 * D), out(b * V);
  auto p = embedding + V * D;
  int row = 0;
  for (auto &q : queries) {
    for (int i = 0; i < q.ids.size(); ++i) {
      auto e = embedding + (i == q.mask ? 103 : q.ids[i]) * D;
      for (int j = 0; j < D; j++)
        x[row * D + j] = e[j] + p[i * D + j];
      row++;
    }
  }
  p += 40 * D;
  norm(x.data(), n, p);
  for (int layer = 0; layer < layers; layer++) {
    dense(x.data(), z.data(), n, D, 3 * D, p);
    row = 0;
    for (auto &q : queries) {
      int len = q.ids.size();
      for (int i = (layer == layers - 1 ? q.mask : 0);
           i < (layer == layers - 1 ? q.mask + 1 : len); i++)
        for (int h = 0; h < H; h++) {
          float scores[40];
          float peak = -1e30f;
          auto base = z.data() + row * 3 * D + h * K;
          auto a = base + i * 3 * D;
          for (int j = 0; j < len; j++) {
            float dot;
            vDSP_dotpr(a, 1, base + j * 3 * D + D, 1, &dot, K);
            scores[j] = dot * .125f;
            peak = max(peak, scores[j]);
          }
          float sum = 0;
          for (int j = 0; j < len; j++)
            sum += scores[j] = expf(scores[j] - peak);
          auto dest = y.data() + (row + i) * D + h * K;
          fill(dest, dest + K, 0);
          for (int j = 0; j < len; j++) {
            float scale = scores[j] / sum;
            auto values = base + j * 3 * D + 2 * D;
            for (int k = 0; k < K; k++)
              dest[k] += scale * values[k];
          }
        }
      row += len;
    }
    // The final block only needs to propagate the masked position.
    if (layer == layers - 1) {
      row = 0;
      for (int i = 0; i < b; i++) {
        int at = row + queries[i].mask;
        if (at != i) {
          copy_n(x.data() + at * D, D, x.data() + i * D);
          copy_n(y.data() + at * D, D, y.data() + i * D);
        }
        row += queries[i].ids.size();
      }
      n = b;
    }
    dense(y.data(), z.data(), n, D, D, p);
    for (int i = 0; i < n * D; i++)
      x[i] += z[i];
    norm(x.data(), n, p);
    dense(x.data(), z.data(), n, D, 4 * D, p, true);
    dense(z.data(), y.data(), n, 4 * D, D, p);
    for (int i = 0; i < n * D; i++)
      x[i] += y[i];
    norm(x.data(), n, p);
  }
  dense(x.data(), y.data(), b, D, D, p, true);
  norm(y.data(), b, p);
  mat(b, D, V, y.data(), embedding, out.data());
  vector<float> scratch(V);
  for (int i = 0; i < b; i++) {
    auto r = out.data() + i * V;
    for (int j = 0; j < V; j++)
      r[j] += p[j];
    float peak = *max_element(r, r + V), sum = 0;
    float minusPeak = -peak;
    vDSP_vsadd(r, 1, &minusPeak, scratch.data(), 1, V);
    vvexpf(scratch.data(), scratch.data(), &V);
    vDSP_sve(scratch.data(), 1, &sum, V);
    float normalizer = peak + logf(sum);
    for (int j = 0; j < V; j++)
      r[j] -= normalizer;
  }
  return out;
#endif
#endif
}
} // namespace masked
#endif
