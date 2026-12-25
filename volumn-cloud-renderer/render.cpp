#include "render.h"

#include "camera_sample.h"
#include "common.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {

CameraSample sampleLegacyCamera(Camera const &camera, double reciprocalSqrtSpp,
                                int x, int y, int stratified_x,
                                int stratified_y) {
  double xOffset =
      (random_double(0, 1) + stratified_x) * reciprocalSqrtSpp - 0.5;
  double yOffset =
      (random_double(0, 1) + stratified_y) * reciprocalSqrtSpp - 0.5;

  CameraSample sample;
  sample.filmX = x + xOffset;
  sample.filmY = y + yOffset;

  if (camera.defocus_angle > 0) {
    vec3 random_distribution_onUnitDisk =
        vec3::generate_random_vector_onUnitDisk();
    sample.lensU = random_distribution_onUnitDisk[0];
    sample.lensV = random_distribution_onUnitDisk[1];
  }

  sample.time = random_double();
  return sample;
}

} // namespace

void render(RenderConfig const &config, Scene const &scene, Camera const &camera,
            LegacySurfaceIntegrator const &integrator, Film &film) {
  if (config.width != camera.imageWidth() ||
      film.width() != camera.imageWidth() ||
      film.height() != camera.imageHeight()) {
    throw std::invalid_argument("Render configuration does not match camera "
                                "or film dimensions");
  }
  if (config.sample_per_pixel <= 0)
    throw std::invalid_argument("Render sample_per_pixel must be positive");

  std::srand(config.seed);

  const int sqrt_spp = int(std::sqrt(config.sample_per_pixel));
  const double reciprocal_sqrt_spp = 1.0 / sqrt_spp;
  for (int y = 0; y < camera.imageHeight(); y++) {
    std::clog << "\rScanlines remaining: " << camera.imageHeight() - y << "    "
              << std::flush;
    for (int x = 0; x < camera.imageWidth(); x++) {
      for (int stratified_y = 0; stratified_y < sqrt_spp; stratified_y++) {
        for (int stratified_x = 0; stratified_x < sqrt_spp; stratified_x++) {
          CameraSample sample = sampleLegacyCamera(
              camera, reciprocal_sqrt_spp, x, y, stratified_x, stratified_y);
          Ray sample_ray = camera.generateRay(sample);
          film.addSample(x, y, integrator.Li(sample_ray, scene));
        }
      }
    }
  }

  std::clog << "\rDone                              \n";
}
