#ifndef COMMON_H
#define COMMON_H

#include <cmath>
#include <iostream>
#include <limits>
#include <memory>

using std::make_shared;
using std::shared_ptr;

double constexpr Infinity_double = std::numeric_limits<double>::infinity();
double constexpr PI = 3.1415926535897932385;

inline double degrees_to_radians(double degrees) { return degrees * PI / 180.0; }

#endif // COMMON_H
