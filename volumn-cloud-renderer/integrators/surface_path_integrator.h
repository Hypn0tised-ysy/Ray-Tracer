#ifndef SURFACE_PATH_INTEGRATOR_H
#define SURFACE_PATH_INTEGRATOR_H

#include "integrators/integrator.h"

// Vacuum only. Count endpoints like Legacy: depth 1 sees emission/sky;
// depth 2 also admits one scatter followed by a light or sky.
class SurfacePathIntegrator final : public Integrator {
public:
  explicit SurfacePathIntegrator(int maxDepth) : maxDepth(maxDepth) {}
  color3 Li(const Ray &ray, const Scene &scene, Sampler &sampler) const override;

private:
  int maxDepth;
};

#endif
