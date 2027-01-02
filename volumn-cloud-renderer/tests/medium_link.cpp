#include "media/constant_medium.h"
#include "geometry/sphere.h"
#include "test_check.h"

#include <cmath>
#include <memory>

int main() {
  Sampler sampler(1);
  auto boundary = std::make_shared<sphere>(point3(0, 0, 0), 1.0, nullptr);
  // Exercise the legacy material's actual make_shared<sphere_pdf>() call.
  // Optical depth 64 guarantees a hit for the sampler's open 53-bit grid.
  constant_medium medium(boundary, 32, color3(1, 1, 1), sampler);
  hit_record record;
  Ray ray(point3(0, 0, -2), vec3(0, 0, 1));
  CHECK(medium.hit(ray, interval(0.0, 4.0), record));
  CHECK(record.material);
  scatter_record scatter;
  CHECK(record.material->Scatter(ray, record, scatter, sampler));
  CHECK(!scatter.skip_pdf && scatter.pdf_ptr);
  const vec3 wi = scatter.pdf_ptr->generate(sampler);
  CHECK(std::abs(wi.norm() - 1) < 1e-12);
  CHECK(scatter.pdf_ptr->value(wi) == 1 / (4 * PI));
}
