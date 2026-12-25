#ifndef SAMPLER_H
#define SAMPLER_H

#include <cstdint>
#include <cstdlib>
#include <stdexcept>

enum class SamplerMode { Legacy, Stratified };

// A sampler belongs to one caller, never to the process. A freshly constructed
// stream (e.g. for procedural textures) is separate from pixel sample streams.
class Sampler {
public:
  explicit Sampler(std::uint32_t seed, SamplerMode mode = SamplerMode::Stratified)
      : mode_(mode), seed_(seed), state_(mix(seed)) {
    // glibc's 128-byte random_r state reproduces the Linux M0 rand() sequence
    // without resetting or consuming another renderer's global random state.
    if (mode_ == SamplerMode::Legacy &&
        initstate_r(seed, legacyState_, sizeof legacyState_, &legacy_) != 0)
      throw std::runtime_error("Cannot initialize legacy random stream");
  }

  // random_data contains pointers into this object's state buffer.
  Sampler(Sampler const &) = delete;
  Sampler &operator=(Sampler const &) = delete;

  void startPixelSample(std::uint32_t x, std::uint32_t y, std::uint32_t index) {
    if (mode_ == SamplerMode::Legacy)
      return; // M0 consumes one sequential stream in scanline order.
    const std::uint64_t pixel = (std::uint64_t(x) << 32) | y;
    const std::uint64_t sample = (std::uint64_t(seed_) << 32) | index;
    state_ = mix(mix(pixel + step) ^ sample);
  }

  // Uniform on [0,1); the high 53 bits are exactly representable as double.
  double next1D() {
    if (mode_ == SamplerMode::Legacy) {
      std::int32_t value;
      random_r(&legacy_, &value);
      return value / (RAND_MAX + 1.0);
    }
    return (nextBits() >> 11) * (1.0 / 9007199254740992.0);
  }

  double nextOpen1D() {
    double u;
    do {
      u = next1D();
    } while (u == 0.0);
    return u;
  }

  // Discrete uniform index in [0,count). Preserve M0's mapping in Legacy.
  std::uint32_t nextIndex(std::uint32_t count) {
    if (count == 0)
      throw std::invalid_argument("Cannot sample an empty range");
    if (mode_ == SamplerMode::Legacy)
      return static_cast<std::uint32_t>(next1D() * count);
    const std::uint32_t threshold = (0u - count) % count;
    std::uint32_t bits;
    do {
      bits = static_cast<std::uint32_t>(nextBits() >> 32);
    } while (bits < threshold);
    return bits % count;
  }

private:
  // SplitMix64; unsigned wraparound is intentional.
  static constexpr std::uint64_t step = 0x9e3779b97f4a7c15ULL;
  static std::uint64_t mix(std::uint64_t z) {
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }
  std::uint64_t nextBits() {
    state_ += step;
    return mix(state_);
  }

  SamplerMode mode_;
  std::uint32_t seed_;
  std::uint64_t state_;
  random_data legacy_{};
  alignas(std::int32_t) char legacyState_[128];
};

#endif // SAMPLER_H
