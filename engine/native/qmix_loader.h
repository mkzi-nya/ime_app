#pragma once
#include <cstdint>
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

struct QMixWeights {
  uint32_t block = 0;
  uint32_t firstCount = 0;
  uint32_t secondCount = 0;
  std::vector<float> firstScales;
  std::vector<float> secondScales;
  std::vector<uint8_t> firstPacked;
  std::vector<int8_t> secondPacked;

  size_t size() const { return size_t(firstCount) + secondCount; }
  float at(size_t index) const {
    if (index >= size() || block == 0) return 0.0f;
    if (index < firstCount) {
      const uint8_t packed = firstPacked[index / 2];
      const int quantized = int((packed >> ((index & 1) * 4)) & 15) - 8;
      return quantized * firstScales[index / block];
    }
    const size_t secondIndex = index - firstCount;
    return int(secondPacked[secondIndex]) * secondScales[secondIndex / block];
  }
  float dot(const float *input, size_t offset, size_t length) const {
    if (!input || offset >= size()) return 0.0f;
    const size_t count = std::min(length, size() - offset);
    float result = 0.0f;
    for (size_t i = 0; i < count; ++i) result += at(offset + i) * input[i];
    return result;
  }
  // Decode only the contiguous slice required by one matrix operation.
  size_t decode(float *out, size_t offset, size_t length) const {
    if (!out || offset >= size()) return 0;
    const size_t count = std::min(length, size() - offset);
    for (size_t i = 0; i < count; ++i) out[i] = at(offset + i);
    return count;
  }
  bool load(const char *filename) {
    block = firstCount = secondCount = 0;
    firstScales.clear();
    secondScales.clear();
    firstPacked.clear();
    secondPacked.clear();
    std::ifstream file(filename, std::ios::binary);
    char magic[8];
    uint32_t fileBlock, first, second, firstScaleBytes, firstBytes, secondScaleBytes,
        secondBytes;
    if (!file.read(magic, 8) ||
        std::string(magic, 8) != "CJQM0012" ||
        !file.read(reinterpret_cast<char *>(&fileBlock), 4) ||
        !file.read(reinterpret_cast<char *>(&first), 4) ||
        !file.read(reinterpret_cast<char *>(&second), 4) ||
        !file.read(reinterpret_cast<char *>(&firstScaleBytes), 4) ||
        !file.read(reinterpret_cast<char *>(&firstBytes), 4) ||
        !file.read(reinterpret_cast<char *>(&secondScaleBytes), 4) ||
        !file.read(reinterpret_cast<char *>(&secondBytes), 4) ||
        fileBlock == 0 || firstScaleBytes % 4 || secondScaleBytes % 4)
      return false;
    if (firstBytes < (first + 1) / 2 || secondBytes < second ||
        firstScaleBytes / 4 != (first + fileBlock - 1) / fileBlock ||
        secondScaleBytes / 4 != (second + fileBlock - 1) / fileBlock)
      return false;
    file.seekg(131072, std::ios::cur);
    if (!file) return false;
    firstScales.resize(firstScaleBytes / 4);
    secondScales.resize(secondScaleBytes / 4);
    firstPacked.resize(firstBytes);
    secondPacked.resize(secondBytes);
    if (!file.read(reinterpret_cast<char *>(firstScales.data()), firstScales.size() * 4) ||
        !file.read(reinterpret_cast<char *>(firstPacked.data()), firstPacked.size()) ||
        !file.read(reinterpret_cast<char *>(secondScales.data()), secondScales.size() * 4) ||
        !file.read(reinterpret_cast<char *>(secondPacked.data()), secondPacked.size()))
      return false;
    this->block = fileBlock;
    firstCount = first;
    secondCount = second;
    return true;
  }
};
