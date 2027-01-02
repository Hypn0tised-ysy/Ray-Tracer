#include "media/medium.h"
#include "test_check.h"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
bool near(vec3 a, vec3 b) { return (a - b).norm() < 1e-12; }

template <typename F> bool rejects(F construct) {
  try {
    construct();
  } catch (const std::invalid_argument &) {
    return true;
  }
  return false;
}
} // namespace

int main() {
  const color3 albedo(0, 0.25, 1);
  const Medium medium(2, albedo);
  for (point3 p : {point3(), point3(1, -7, 0.5)}) {
    const MediumProperties properties = medium.propertiesAt(p);
    CHECK(properties.sigmaT == 2 && near(properties.albedo, albedo));
    CHECK(near(properties.sigmaS(), color3(0, 0.5, 2)));
    CHECK(near(properties.sigmaA(), color3(2, 1.5, 0)));
  }
  const MediumProperties vacuum = Medium(0, albedo).propertiesAt(point3());
  CHECK(vacuum.sigmaT == 0);
  CHECK(vacuum.sigmaS().norm() == 0 && vacuum.sigmaA().norm() == 0);

  const point3 start(2, -3, 5);
  const vec3 z(0, 0, 1);
  for (double scale : {0.125, 1.0, 7.0, 11.0}) {
    const Ray ray(start, scale * z, 0.375);
    const MediumSegment segment(ray, interval(1 / scale, 3 / scale));
    CHECK(near(segment.origin(), point3(2, -3, 6)));
    CHECK(near(segment.unitDirection(), z));
    CHECK(std::abs(segment.length() - 2) < 1e-12);
    CHECK(segment.time() == 0.375);
    CHECK(near(segment.at(0.75), point3(2, -3, 6.75)));
    CHECK(std::abs(segment.parameterAt(0.75) - 1.75 / scale) < 1e-12);
    CHECK(near(segment.at(segment.length()), point3(2, -3, 8)));
    CHECK(std::abs(estimateTr(medium, segment) - std::exp(-4.0)) < 1e-10);
    std::cout << "scale=" << scale << " length=" << segment.length()
              << " origin=" << segment.origin() << " time=" << segment.time() << '\n';
  }

  const Ray oblique(start, vec3(-2, 3, -6), 0.75);
  const MediumSegment diagonal(oblique, interval(0.5, 2.5));
  CHECK(near(diagonal.origin(), point3(1, -1.5, 2)));
  CHECK(std::abs(diagonal.unitDirection().norm() - 1) < 1e-12);
  CHECK(std::abs(diagonal.length() - 14) < 1e-12);
  CHECK(near(diagonal.at(7), point3(-1, 1.5, -4)));
  CHECK(std::abs(diagonal.parameterAt(7) - 1.5) < 1e-12);

  // Squaring the original direction would underflow or overflow.
  for (double scale : {1e-200, 1e200}) {
    const MediumSegment segment(Ray(start, scale * z), interval(0, 1 / scale));
    CHECK(near(segment.unitDirection(), z));
    CHECK(std::abs(segment.length() - 1) < 1e-12);
  }

  const double inf = std::numeric_limits<double>::infinity();
  const double nan = std::numeric_limits<double>::quiet_NaN();
  for (double bad : {-0.01, inf, -inf, nan})
    CHECK(rejects([&] { Medium(bad, albedo); }));
  for (int c = 0; c < 3; ++c) {
    for (double bad : {-0.01, 1.01, inf, -inf, nan}) {
      color3 rgb = albedo;
      rgb[c] = bad;
      CHECK(rejects([&] { Medium(0, rgb); }));
      CHECK(rejects([&] { Medium(2, rgb); }));
    }
  }

  for (interval bad : {interval(-1, 2), interval(3, 2), interval(inf, inf),
                       interval(-inf, 0), interval(0, -inf), interval(nan, 1),
                       interval(0, nan)})
    CHECK(rejects([&] { MediumSegment(oblique, bad); }));
  for (vec3 d : {vec3(), vec3(nan, 1, 0), vec3(1, inf, 0), vec3(1, 0, -inf)})
    CHECK(rejects([&] { MediumSegment(Ray(start, d), interval(0, 1)); }));
  CHECK(rejects([&] { MediumSegment(Ray(point3(inf, 0, 0), z), interval(0, 1)); }));
  CHECK(rejects([&] { MediumSegment(Ray(start, z, nan), interval(0, 1)); }));
}
