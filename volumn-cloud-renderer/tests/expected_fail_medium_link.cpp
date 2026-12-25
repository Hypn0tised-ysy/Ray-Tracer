#include "media/constant_medium.h"
#include "geometry/sphere.h"

#include <memory>

int main() {
  Sampler sampler(1);
  auto boundary = std::make_shared<sphere>(point3(0, 0, 0), 1.0, nullptr);
  auto medium =
      std::make_shared<constant_medium>(boundary, 0.5, color3(1, 1, 1), sampler);
  hit_record record;
  Ray ray(point3(0, 0, -2), vec3(0, 0, 1));
  medium->hit(ray, interval(0.0, 4.0), record);
  return 0;
}
