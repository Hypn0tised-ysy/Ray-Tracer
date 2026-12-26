#ifndef LEGACY_SURFACE_INTEGRATOR_H
#define LEGACY_SURFACE_INTEGRATOR_H

#include "integrators/integrator.h"
#include "core/color.h"
#include "geometry/hittable.h"
#include "core/ray.h"
#include "sampling/sampler.h"
#include "scene/scene.h"

class LegacySurfaceIntegrator final : public Integrator {
public:
  explicit LegacySurfaceIntegrator(int maxDepth) : max_depth(maxDepth) {}

  color3 Li(Ray const &ray, Scene const &scene, Sampler &sampler) const override;

private:
  color3 rayColor(Ray const &ray, int depth, Scene const &scene,
                  Sampler &sampler) const;
  color3 scatteredColor(Ray const &ray, int depth, hit_record &record,
                        Scene const &scene, Sampler &sampler) const;

  int max_depth;
};

#endif // LEGACY_SURFACE_INTEGRATOR_H
