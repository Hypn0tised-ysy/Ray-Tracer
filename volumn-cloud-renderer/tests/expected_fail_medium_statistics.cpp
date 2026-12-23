#include "bvh.h"
#include "constant_medium.h"
#include "pdf.h"
#include "sphere.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>

// Isolate the single-leaf BVH statistics defect from the separate known
// undefined sphere_pdf::sphere_pdf() link error in this M0 probe.
sphere_pdf::sphere_pdf() {}

namespace {

constexpr int kSampleCount = 200000;
constexpr int kKnownDefectExitCode = 42;
constexpr int kDirectUnexpectedExitCode = 10;
constexpr int kBvhResolvedExitCode = 11;
constexpr int kBvhUnexpectedExitCode = 12;

double measure_rate(const hittable &target) {
  std::srand(42);
  int hit_count = 0;
  hit_record record;
  record.textureCoordinate = {0.0, 0.0};
  Ray ray(point3(0, 0, -2), vec3(0, 0, 1));
  for (int i = 0; i < kSampleCount; ++i) {
    hit_count += target.hit(ray, interval(0.0, 4.0), record);
  }
  return static_cast<double>(hit_count) / kSampleCount;
}

double binomial_tolerance(double probability) {
  return 4.0 * std::sqrt(probability * (1.0 - probability) / kSampleCount);
}

} // namespace

int main() {
  auto boundary = std::make_shared<sphere>(point3(0, 0, 0), 1.0, nullptr);
  auto medium =
      std::make_shared<constant_medium>(boundary, 0.5, color3(1, 1, 1));
  bvh_node tree{hittable_list(medium)};

  const double single_expected = 1.0 - std::exp(-1.0);
  const double double_expected = 1.0 - std::exp(-2.0);
  const double single_tolerance = binomial_tolerance(single_expected);
  const double double_tolerance = binomial_tolerance(double_expected);

  const double direct_rate = measure_rate(*medium);
  const double bvh_rate = measure_rate(tree);

  const bool direct_matches_single =
      std::fabs(direct_rate - single_expected) <= single_tolerance;
  const bool bvh_matches_single =
      std::fabs(bvh_rate - single_expected) <= single_tolerance;
  const bool bvh_matches_double =
      std::fabs(bvh_rate - double_expected) <= double_tolerance;

  std::cout << "direct_rate=" << direct_rate
            << " expected_single=" << single_expected
            << " tolerance_single=" << single_tolerance
            << " matches_single=" << (direct_matches_single ? "yes" : "no")
            << "\n";
  std::cout << "bvh_rate=" << bvh_rate
            << " expected_single=" << single_expected
            << " tolerance_single=" << single_tolerance
            << " matches_single=" << (bvh_matches_single ? "yes" : "no")
            << " expected_double=" << double_expected
            << " tolerance_double=" << double_tolerance
            << " matches_double=" << (bvh_matches_double ? "yes" : "no")
            << "\n";

  if (!direct_matches_single) {
    std::cout << "UNEXPECTED: direct medium collision rate does not match "
                 "1-exp(-1)\n";
    return kDirectUnexpectedExitCode;
  }

  if (bvh_matches_double) {
    std::cout << "KNOWN_DEFECT: direct matches single scattering; single-leaf "
                 "BVH matches double-sampling 1-exp(-2)\n";
    return kKnownDefectExitCode;
  }

  if (bvh_matches_single) {
    std::cout << "DEFECT_RESOLVED: single-leaf BVH now matches single "
                 "scattering; update this expected-failure test\n";
    return kBvhResolvedExitCode;
  }

  std::cout << "UNEXPECTED: single-leaf BVH matches neither 1-exp(-1) nor "
               "1-exp(-2)\n";
  return kBvhUnexpectedExitCode;
}
