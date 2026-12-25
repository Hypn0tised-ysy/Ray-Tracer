#include "geometry/bvh.h"
#include "media/constant_medium.h"
#include "geometry/sphere.h"

#include <cmath>
#include <iostream>
#include <memory>

// Test-only stub: the separate production link probe must still fail.
sphere_pdf::sphere_pdf() {}

bool checkRate(unsigned seed, SamplerMode mode, double scale) {
  Sampler directSampler(seed, mode), treeSampler(seed, mode);
  auto boundary = std::make_shared<sphere>(point3(0, 0, 0), 1.0, nullptr);
  constant_medium direct(boundary, 0.5, color3(1, 1, 1), directSampler);
  auto medium = std::make_shared<constant_medium>(
      boundary, 0.5, color3(1, 1, 1), treeSampler);
  bvh_node tree{hittable_list(medium)};

  // World segment length 2, optical thickness 1 regardless of |d|.
  const Ray ray(point3(0, 0, -2), vec3(0, 0, scale));
  const interval range(0, 4 / scale);
  const int count = 200000;
  const double expected = 1 - std::exp(-1.0);
  const double tolerance = 4 * std::sqrt(expected * (1 - expected) / count);
  int directHits = 0, treeHits = 0;
  for (int i = 0; i < count; ++i) {
    hit_record a, b;
    bool hitA = direct.hit(ray, range, a);
    bool hitB = tree.hit(ray, range, b);
    directHits += hitA;
    treeHits += hitB;
    if (hitA != hitB || (hitA && a.factorOfDirection != b.factorOfDirection)) {
      std::cerr << "Single leaf changed the event at trial " << i << '\n';
      return false;
    }
  }
  const double directRate = double(directHits) / count;
  const double treeRate = double(treeHits) / count;
  std::cout << "seed=" << seed << " scale=" << scale
            << " direct=" << directRate << " BVH=" << treeRate
            << " expected=" << expected << " tolerance=" << tolerance << '\n';
  return std::abs(directRate - expected) <= tolerance &&
         std::abs(treeRate - expected) <= tolerance;
}

int main() {
  for (double scale : {1.0, 7.0}) {
    if (!checkRate(42, SamplerMode::Legacy, scale) ||
        !checkRate(42, SamplerMode::Stratified, scale) ||
        !checkRate(137, SamplerMode::Stratified, scale))
      return 1;
  }
}
