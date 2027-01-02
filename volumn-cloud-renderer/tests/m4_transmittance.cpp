#include "media/medium.h"
#include "test_check.h"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <limits>

int main() {
  const color3 albedo(0.2, 0.5, 0.8);
  const Ray ray(point3(1, -2, 3), vec3(0, 0, 1), 0.625);
  const double inf = std::numeric_limits<double>::infinity();
  struct Case {
    double sigmaT, length, expected;
  };
  const Case cases[] = {
      {0, 10, 1}, {0.5, 0, 1}, {0.5, 2, 0.36787944117144232},
      {1, 2, 0.13533528323661269}, {2, 5, 0.00004539992976248485},
      {0.5, inf, 0}, {0, inf, 1}, {1, 1e-12, 1 - 1e-12}, {2, 1000, 0}};

  // No Sampler in the API; also guard against hidden use of the global RNG.
  std::srand(137);
  const int next = std::rand();
  std::srand(137);
  std::cout << std::setprecision(17);
  for (const Case &test : cases) {
    const Medium medium(test.sigmaT, albedo);
    const MediumSegment segment(ray, interval(0, test.length));
    const double tr = estimateTr(medium, segment);
    const double error = std::abs(tr - test.expected);
    std::cout << "sigmaT=" << test.sigmaT << " D=" << test.length
              << " Tr=" << tr << " abs_error=" << error << '\n';
    CHECK(segment.length() == test.length);
    CHECK(std::isfinite(tr) && tr >= 0 && tr <= 1);
    CHECK(error <= 1e-10);
    if (test.length == 1e-12)
      CHECK(error <= std::numeric_limits<double>::epsilon());
    if (test.expected == 0 || test.expected == 1)
      CHECK(tr == test.expected);
    else
      CHECK(tr > 0 && tr < 1);
    CHECK(estimateTr(medium, segment) == tr);
    CHECK(estimateTr(Medium(test.sigmaT, color3()), segment) == tr);
  }
  CHECK(std::rand() == next);

  const Medium medium(0.5, albedo);
  const Ray oblique(point3(), vec3(0, -3, 4), 0.125);
  const double whole = estimateTr(medium, MediumSegment(oblique, interval(1, 2)));
  const double first = estimateTr(medium, MediumSegment(oblique, interval(1, 1.25)));
  const double last = estimateTr(medium, MediumSegment(oblique, interval(1.25, 2)));
  CHECK(std::abs(whole - std::exp(-2.5)) <= 1e-10);
  CHECK(std::abs(first * last - whole) <= 1e-10);
  CHECK(estimateTr(medium, MediumSegment(oblique, interval(2, 2))) == 1);
  std::cout << "split abs_error=" << std::abs(first * last - whole) << '\n';

  // Rescale the physical scene (not just the ray parameterization).
  for (double k : {1e-12, 0.25, 7.0, 1e12}) {
    const Medium scaled(0.5 / k, albedo);
    const MediumSegment segment(ray, interval(0, 5 * k));
    CHECK(std::abs(estimateTr(scaled, segment) - whole) <= 1e-10);
  }
}
