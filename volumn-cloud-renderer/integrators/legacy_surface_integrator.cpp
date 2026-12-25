#include "integrators/legacy_surface_integrator.h"

#include "shading/material.h"
#include "sampling/pdf.h"

#include <memory>

color3 LegacySurfaceIntegrator::Li(Ray const &ray, Scene const &scene,
                                  Sampler &sampler) const {
  return rayColor(ray, max_depth, scene, sampler);
}

color3 LegacySurfaceIntegrator::rayColor(Ray const &ray, int depth,
                                         Scene const &scene,
                                         Sampler &sampler) const {
  if (depth <= 0)
    return color3(0, 0, 0);

  hit_record record;

  if (!scene.world.hit(ray, interval(0.001, Infinity_double), record))
    return scene.background;

  return scatteredColor(ray, depth, record, scene, sampler);
}

color3 LegacySurfaceIntegrator::scatteredColor(Ray const &ray, int depth,
                                               hit_record &record,
                                               Scene const &scene,
                                               Sampler &sampler) const {
  color3 color_from_emission = record.material->emitted(
      ray, record, record.textureCoordinate.u, record.textureCoordinate.v,
      record.hitPoint);

  scatter_record scatter_rec;
  if (!record.material->Scatter(ray, record, scatter_rec, sampler))
    return color_from_emission;

  if (scatter_rec.skip_pdf)
    return cwiseProduct(
        scatter_rec.attenuation,
        rayColor(scatter_rec.skip_pdf_ray, depth - 1, scene, sampler));

  // With no lights the only proposal is the material, with probability 1.
  vec3 direction;
  double pdf_value;
  if (scene.lights.objects.empty()) {
    direction = scatter_rec.pdf_ptr->generate(sampler);
    pdf_value = scatter_rec.pdf_ptr->value(direction);
  } else {
    auto light = std::make_shared<hittable_pdf>(scene.lights, record.hitPoint);
    mixture_pdf proposal(light, scatter_rec.pdf_ptr);
    direction = proposal.generate(sampler);
    pdf_value = proposal.value(direction);
  }
  Ray scattered_ray(record.hitPoint, direction, ray.getTime());
  auto scattering_pdf =
      record.material->Scatter_pdf(ray, record, scattered_ray);

  color3 sample_color = rayColor(scattered_ray, depth - 1, scene, sampler);
  color3 color_from_scatter =
      cwiseProduct(scatter_rec.attenuation * scattering_pdf, sample_color) /
      pdf_value;

  return color_from_scatter + color_from_emission;
}
