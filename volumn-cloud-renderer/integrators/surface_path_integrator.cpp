#include "integrators/surface_path_integrator.h"

#include "scene/scene.h"
#include "shading/material.h"
#include <cmath>
#include <stdexcept>

namespace {

color3 directLighting(const Scene &scene, const hit_record &hit, vec3 wo,
                      const BSDF &bsdf, double time, Sampler &sampler) {
  const LightSample light = scene.sampleLight(hit.hitPoint, sampler);
  const double cosine = hit.normalAgainstRay * light.wi;
  const double p = light.probability();
  if (cosine <= 0 || p == 0)
    return color3();
  if (!(p > 0) || !std::isfinite(p))
    throw std::domain_error("Invalid light sampling probability");

  const double visible = scene.visibilityTr(hit.hitPoint, hit.normalAgainstRay,
                                            light, time);
  // p = P(select) * q_omega, or P(select) * 1 for a distant light.
  return cwiseProduct(bsdf.eval(wo, light.wi), light.Li) * (cosine * visible / p);
}

} // namespace

color3 SurfacePathIntegrator::Li(const Ray &primary, const Scene &scene,
                                 Sampler &sampler) const {
  Ray ray = primary;
  color3 L, beta(1, 1, 1);
  bool previousNEE = false;
  for (int depth = 0; depth < maxDepth; ++depth) {
    hit_record hit;
    // Use the same refined geometry for emission, NEE and BSDF continuation.
    if (!scene.world.hit(ray, interval(0, Infinity_double), hit,
                         HitMode::RefineSurface)) {
      // Uniform sky has no competing direct-light estimator in M3.
      const vec3 wi = unit_vector(ray.getDirection());
      L += cwiseProduct(beta, scene.environment().Le(wi));
      break;
    }

    if (!hit.material)
      throw std::logic_error("Surface hit has no material");
    const auto &mat = *hit.material;
    const auto &uv = hit.textureCoordinate;
    const color3 Le = mat.emitted(ray, hit, uv.u, uv.v, hit.hitPoint);
    // Only suppress a direct hit already represented by the previous NEE.
    // Primary, specular and unregistered emitters always retain emission.
    if ((Le.x != 0 || Le.y != 0 || Le.z != 0) &&
        (!previousNEE || !scene.coversEmitter(hit.primitive)))
      L += cwiseProduct(beta, Le);
    if (depth + 1 >= maxDepth)
      break;

    const BSDF bsdf = mat.bsdf(hit);
    if (bsdf.empty())
      break;
    const vec3 wo = -unit_vector(ray.getDirection());
    const bool useNEE = bsdf.hasContinuous() && scene.hasDirectLights();
    if (useNEE)
      L += cwiseProduct(beta, directLighting(scene, hit, wo, bsdf,
                                            ray.getTime(), sampler));

    const BSDFSample s = bsdf.sample(wo, sampler);
    if (!s.isDelta() && s.pdf == 0)
      break;
    beta = cwiseProduct(beta, s.weight);
    if (beta.x == 0 && beta.y == 0 && beta.z == 0)
      break;
    previousNEE = useNEE && !s.isDelta();
    ray = Ray(offsetOrigin(hit.hitPoint, hit.normalAgainstRay, s.wi),
              s.wi, ray.getTime());
  }
  return L;
}
