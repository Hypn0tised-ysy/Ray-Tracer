#include "legacy_surface_integrator.h"

#include "material.h"
#include "pdf.h"

#include <memory>

color3 LegacySurfaceIntegrator::Li(Ray const &ray, Scene const &scene) const {
  return rayColor(ray, max_depth, scene);
}

color3 LegacySurfaceIntegrator::rayColor(Ray const &ray, int depth,
                                         Scene const &scene) const {
  if (depth <= 0)
    return color3(0, 0, 0);

  hit_record record;

  if (!scene.world.hit(ray, interval(0.001, Infinity_double), record))
    return scene.background;

  return scatteredColor(ray, depth, record, scene);
}

color3 LegacySurfaceIntegrator::scatteredColor(Ray const &ray, int depth,
                                               hit_record &record,
                                               Scene const &scene) const {
  color3 attenuation;
  Ray scattered_ray;
  color3 color_from_emission = record.material->emitted(
      ray, record, record.textureCoordinate.u, record.textureCoordinate.v,
      record.hitPoint);

  scatter_record scatter_rec;
  if (!record.material->Scatter(ray, record, scatter_rec))
    return color_from_emission;

  if (scatter_rec.skip_pdf)
    return cwiseProduct(
        scatter_rec.attenuation,
        rayColor(scatter_rec.skip_pdf_ray, depth - 1, scene));

  auto light_ptr = std::make_shared<hittable_pdf>(scene.lights, record.hitPoint);
  mixture_pdf p(light_ptr, scatter_rec.pdf_ptr);

  scattered_ray = Ray(record.hitPoint, p.generate(), ray.getTime());
  auto pdf_value = p.value(scattered_ray.getDirection());
  auto scattering_pdf =
      record.material->Scatter_pdf(ray, record, scattered_ray);

  color3 sample_color = rayColor(scattered_ray, depth - 1, scene);
  color3 color_from_scatter =
      cwiseProduct(scatter_rec.attenuation * scattering_pdf, sample_color) /
      pdf_value;

  return color_from_scatter + color_from_emission;
}
