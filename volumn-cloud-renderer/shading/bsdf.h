#ifndef BSDF_H
#define BSDF_H

#include "core/color.h"
#include "sampling/sampler.h"

// World-space unit directions point away from the interaction. weight already
// includes the cosine and division by the sampling density (or branch mass).
struct BSDFSample {
  vec3 wi;
  color3 weight;
  double pdf = 0;  // continuous density per steradian
  double mass = 0; // discrete probability for specular events only
  bool isDelta() const { return mass > 0; }
};

// One lobe per material in M3. n faces wo. No heap allocation per bounce.
class BSDF {
public:
  enum class Kind { None, Lambertian, Mirror, Dielectric };

  BSDF() = default;
  static BSDF diffuse(vec3 n, color3 rho) {
    return BSDF(Kind::Lambertian, n, rho, 1);
  }
  static BSDF mirror(vec3 n, color3 rho) {
    return BSDF(Kind::Mirror, n, rho, 1);
  }
  static BSDF glass(vec3 n, double etaIncidentOverTransmitted);

  bool empty() const { return kind == Kind::None; }
  bool hasContinuous() const { return kind == Kind::Lambertian; }
  color3 eval(vec3 wo, vec3 wi) const; // f, not f*cos
  double pdf(vec3 wo, vec3 wi) const;  // solid angle, zero for Delta
  BSDFSample sample(vec3 wo, Sampler &sampler) const;

private:
  BSDF(Kind kind, vec3 n, color3 rho, double eta)
      : kind(kind), n(n), rho(rho), eta(eta) {}
  Kind kind = Kind::None;
  vec3 n;
  color3 rho;
  double eta = 1;
};

#endif
