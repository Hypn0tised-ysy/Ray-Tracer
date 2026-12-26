#ifndef INTEGRATOR_H
#define INTEGRATOR_H

#include "core/color.h"
#include "core/ray.h"

struct Scene;
class Sampler;

class Integrator {
public:
  virtual ~Integrator() = default;
  virtual color3 Li(const Ray &ray, const Scene &scene, Sampler &sampler) const = 0;
};

#endif
