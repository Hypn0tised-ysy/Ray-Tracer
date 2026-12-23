#include "odr_headers.h"

double odr_probe_value() {
  vec3 sum = vec3(1, 2, 3) + vec3(4, 5, 6);
  interval range(0.0, 1.0);
  return degrees_to_radians(180.0) + range.length() +
         linear_to_gamma(4.0) + sum.x;
}
