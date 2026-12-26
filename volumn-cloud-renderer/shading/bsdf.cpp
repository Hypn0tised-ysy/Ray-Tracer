#include "shading/bsdf.h"

#include "core/orthonormalbasis.h"
#include "sampling/sampling.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

BSDF BSDF::glass(vec3 n, double eta) {
  if (!(eta > 0) || !std::isfinite(eta))
    throw std::invalid_argument("Invalid relative index of refraction");
  return BSDF(Kind::Dielectric, n, color3(1, 1, 1), eta);
}

color3 BSDF::eval(vec3 wo, vec3 wi) const {
  return hasContinuous() && n * wo > 0 && n * wi > 0 ? rho / PI : color3();
}

double BSDF::pdf(vec3 wo, vec3 wi) const {
  return hasContinuous() && n * wo > 0 ? std::max(0.0, n * wi) / PI : 0;
}

BSDFSample BSDF::sample(vec3 wo, Sampler &sampler) const {
  BSDFSample s;
  if (empty() || n * wo <= 0)
    return s;
  if (hasContinuous()) {
    s.wi = onb(n).transform(sampleCosineHemisphere(sampler));
    s.pdf = pdf(wo, s.wi);
    s.weight = rho; // (rho/pi) * cos / (cos/pi)
    return s;
  }

  s.wi = reflect(-wo, n);
  s.weight = rho;
  s.mass = 1;
  if (kind == Kind::Mirror)
    return s;

  // Exact unpolarized Fresnel. Sample reflection/transmission with their
  // Fresnel masses so these factors cancel in the continuation weight.
  if (eta == 1) {
    s.wi = -wo; // no interface, including near-grazing incidence
    return s;
  }
  const double ci = std::min(1.0, n * wo);
  const double sin2t = eta * eta * std::max(0.0, 1 - ci * ci);
  if (sin2t >= 1)
    return s; // total internal reflection
  const double ct = std::sqrt(1 - sin2t);
  const double rs = (eta * ci - ct) / (eta * ci + ct);
  const double rp = (ci - eta * ct) / (ci + eta * ct);
  const double F = 0.5 * (rs * rs + rp * rp);
  if (sampler.next1D() < F) {
    s.mass = F;
  } else {
    s.wi = eta * (ci * n - wo) - ct * n;
    s.mass = 1 - F;
    s.weight *= eta * eta; // radiance transport: (eta_i/eta_t)^2
  }
  return s;
}
