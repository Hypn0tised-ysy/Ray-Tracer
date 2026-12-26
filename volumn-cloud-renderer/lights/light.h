#ifndef LIGHT_H
#define LIGHT_H

#include "core/color.h"
#include "sampling/sampler.h"
#include <memory>

class quad;
class hittable;

// Unit world direction from the receiver to the source. Li is unweighted;
// distant Li is integrated over the directional impulse, not per steradian.
struct LightSample {
  vec3 wi;
  color3 Li;
  double distance = Infinity_double; // world length
  point3 endpoint;                  // finite lights only
  vec3 endpointNormal;
  double selectionPMF = 1;
  double pdf = 0;  // conditional solid-angle density
  double mass = 0; // conditional Delta mass
  bool isDelta() const { return mass > 0; }
  double probability() const { return selectionPMF * (isDelta() ? mass : pdf); }
};

class Light {
public:
  virtual ~Light() = default;
  virtual LightSample sampleLi(point3 p, Sampler &sampler) const = 0;
  virtual double pdfLi(point3 p, vec3 wi) const = 0; // unit wi, sr^-1
  virtual const hittable *emitter() const { return nullptr; }
};

class QuadAreaLight final : public Light {
public:
  QuadAreaLight(point3 corner, vec3 u, vec3 v, color3 emission);
  LightSample sampleLi(point3 p, Sampler &sampler) const override;
  double pdfLi(point3 p, vec3 wi) const override;
  const hittable *emitter() const override;
  std::shared_ptr<quad> shape() const { return surface; }

private:
  std::shared_ptr<quad> surface;
  color3 emission;
};

class DistantLight final : public Light {
public:
  DistantLight(vec3 towardSource, color3 intensity);
  LightSample sampleLi(point3, Sampler &) const override;
  double pdfLi(point3, vec3) const override { return 0; }

private:
  vec3 direction;
  color3 intensity;
};

// In M3 a constant sky is evaluated on escape, never added to the NEE set.
class UniformInfiniteLight final : public Light {
public:
  explicit UniformInfiniteLight(color3 radiance) : radiance(radiance) {}
  color3 Le(vec3) const { return radiance; }
  LightSample sampleLi(point3 p, Sampler &sampler) const override;
  double pdfLi(point3, vec3) const override { return 1 / (4 * PI); }

private:
  color3 radiance;
};

#endif
