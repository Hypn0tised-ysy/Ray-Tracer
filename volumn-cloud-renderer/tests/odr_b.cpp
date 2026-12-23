#include "odr_headers.h"

#include <cmath>

double odr_probe_value();

int main() {
  const double expected = PI + 1.0 + 2.0 + 5.0;
  if (std::fabs(odr_probe_value() - expected) > 1e-12)
    return 1;
  return 0;
}
