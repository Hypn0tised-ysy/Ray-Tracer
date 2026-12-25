#ifndef VEC3_H
#define VEC3_H

#include "core/common.h"
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <ostream>

class vec3 {
public:
  union {
    struct {
      double x;
      double y;
      double z;
    };
    struct {
      double r;
      double g;
      double b;
    };
    double element[3];
  };
  vec3() : element{0.0, 0.0, 0.0} {};
  vec3(double _x, double _y, double _z) : element{_x, _y, _z} {};

  double norm() const { return std::sqrt(norm_square()); };
  double norm_square() const { return x * x + y * y + z * z; }

  bool nearZero() {
    double epsilon = 1e-8;
    return (std::fabs(x) < epsilon) && (std::fabs(y) < epsilon) &&
           (std::fabs(z) < epsilon);
  }

  double operator[](int ith_element) const {
    assert(0 <= ith_element && ith_element <= 2);
    return element[ith_element];
  }
  double &operator[](int ith_element) {
    assert(0 <= ith_element && ith_element <= 2);
    return element[ith_element];
  }

  vec3 operator-() const { return vec3(-x, -y, -z); }

  vec3 &operator+=(vec3 const &vectorToAdd) {
    x += vectorToAdd.x;
    y += vectorToAdd.y;
    z += vectorToAdd.z;
    return *this;
  }

  vec3 &operator*=(double factor) {
    x *= factor;
    y *= factor;
    z *= factor;
    return *this;
  }

  vec3 &operator/=(double divisor) {
    double reciprocal_divisor = 1 / divisor;
    *this *= reciprocal_divisor;
    return *this;
  }
};

using point3 = vec3;

inline std::ostream &operator<<(std::ostream &out, vec3 const &vector) {
  out << vector.x << ' ' << vector.y << ' ' << vector.z;
  return out;
}

inline vec3 operator+(vec3 const &leftVector, vec3 const &rightVector) {
  return vec3(leftVector.x + rightVector.x, leftVector.y + rightVector.y,
              leftVector.z + rightVector.z);
}

inline vec3 operator-(vec3 const &leftVector, vec3 const &rightVector) {
  return vec3(leftVector.x - rightVector.x, leftVector.y - rightVector.y,
              leftVector.z - rightVector.z);
}

inline vec3 cwiseProduct(vec3 const &leftVector, vec3 const &rightVector) {
  return vec3(leftVector.x * rightVector.x, leftVector.y * rightVector.y,
              leftVector.z * rightVector.z);
}

inline vec3 operator*(double factor, vec3 const &vector) {
  return vec3(vector.x * factor, vector.y * factor, vector.z * factor);
}

inline vec3 operator*(vec3 const &vector, double factor) { return factor * vector; }

inline vec3 operator/(vec3 const &vector, double divisor) {
  return (1 / divisor) * vector;
}

inline double dotProduct(vec3 const &leftVector, vec3 const &rightVector) {
  return leftVector.x * rightVector.x + leftVector.y * rightVector.y +
         leftVector.z * rightVector.z;
}

inline double operator*(vec3 const &leftVector, vec3 const &rightVector) {
  return leftVector.x * rightVector.x + leftVector.y * rightVector.y +
         leftVector.z * rightVector.z;
}

inline vec3 crossProduct(vec3 const &leftVector, vec3 const &rightVector) {
  return vec3(leftVector.y * rightVector.z - leftVector.z * rightVector.y,
              leftVector.z * rightVector.x - leftVector.x * rightVector.z,
              leftVector.x * rightVector.y - leftVector.y * rightVector.x);
}

inline vec3 unit_vector(vec3 const &vector) { return vector / vector.norm(); }

inline vec3 project(vec3 const &a, vec3 const &ontoB) {
  return (a * ontoB / ontoB.norm_square()) * ontoB;
}

inline vec3 reflect(vec3 const &incidentRay, vec3 const &normal) {
  return incidentRay - 2 * project(incidentRay, normal);
}

inline vec3 refract(vec3 const &incidentDirection, vec3 const &normal,
             double etaIncidentOverEtaRefract) {
  vec3 a = unit_vector(incidentDirection), n = unit_vector(normal);
  vec3 refract_n_parallel, refract_n_perpendicular;
  double cos_theta = std::fmin(-(a * n), 1.0);
  refract_n_perpendicular = etaIncidentOverEtaRefract * (a + cos_theta * n);
  refract_n_parallel =
      -std::sqrt(std::fabs(1 - refract_n_perpendicular.norm_square())) * n;
  return refract_n_parallel + refract_n_perpendicular;
}

#endif