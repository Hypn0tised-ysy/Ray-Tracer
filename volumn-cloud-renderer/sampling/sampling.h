#ifndef SAMPLING_H
#define SAMPLING_H

#include "sampling/sampler.h"
#include "core/vec3.h"

// Fixed evaluation order even under C++11.
inline vec3 sampleSignedCube(Sampler &sampler) {
  const double x = 2 * sampler.next1D() - 1;
  const double y = 2 * sampler.next1D() - 1;
  const double z = 2 * sampler.next1D() - 1;
  return vec3(x, y, z);
}

// Uniform unit direction, density 1/(4 pi) per steradian.
inline vec3 sampleUnitSphere(Sampler &sampler) {
  for (;;) {
    const vec3 v = sampleSignedCube(sampler);
    const double r2 = v.norm_square();
    if (r2 > 0 && r2 <= 1)
      return v / std::sqrt(r2);
  }
}

// Local +Z hemisphere, density cos(theta)/pi per steradian.
inline vec3 sampleCosineHemisphere(Sampler &sampler) {
  const double phi = 2 * PI * sampler.next1D();
  const double r2 = sampler.next1D();
  return vec3(std::cos(phi) * std::sqrt(r2), std::sin(phi) * std::sqrt(r2),
              std::sqrt(1 - r2));
}

// Lens plane: uniform area density 1/pi. P(R <= r) = r^2.
inline vec3 sampleUnitDisk(Sampler &sampler) {
  const double r = std::sqrt(sampler.next1D());
  const double phi = 2 * PI * sampler.next1D();
  return vec3(r * std::cos(phi), r * std::sin(phi), 0);
}

#endif // SAMPLING_H
