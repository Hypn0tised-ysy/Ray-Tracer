#ifndef VOLUMN_CLOUD_RENDERER_MEDIUM_H
#define VOLUMN_CLOUD_RENDERER_MEDIUM_H

#include "core/color.h"
#include "core/interval.h"
#include "core/ray.h"

// Coefficients are inverse world lengths. RGB albedo is dimensionless.
struct MediumProperties {
  double sigmaT;
  color3 albedo;

  color3 sigmaS() const { return sigmaT * albedo; }
  color3 sigmaA() const { return sigmaT * (color3(1, 1, 1) - albedo); }
};

// Homogeneous, non-emissive medium. All channels share one extinction.
class Medium {
public:
  Medium(double sigmaT, color3 albedo);
  MediumProperties propertiesAt(point3 /*pWorld*/) const { return properties_; }

private:
  MediumProperties properties_;
};

// Original forward ray interval [t0, t1], reparameterized by world distance
// from ray.at(t0). The ray need not be normalized; only t1 may be +infinity.
class MediumSegment {
public:
  MediumSegment(const Ray &ray, interval range);

  point3 origin() const { return origin_; }
  vec3 unitDirection() const { return unitDirection_; }
  double length() const { return length_; }
  double time() const { return time_; } // shutter time, not ray parameter

  // For finite world distances s in [0, length()].
  point3 at(double s) const { return origin_ + s * unitDirection_; }
  double parameterAt(double s) const {
    return static_cast<double>(t0_ + s / directionLength_);
  }

private:
  point3 origin_;
  vec3 unitDirection_;
  double length_, time_, t0_;
  long double directionLength_;
};

// Deterministic Beer-Lambert transmittance, not a sampled event weight.
double estimateTr(const Medium &medium, const MediumSegment &segment);

#endif
