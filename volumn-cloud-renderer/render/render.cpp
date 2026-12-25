#include "render/render.h"

#include "camera/camera_sample.h"
#include "sampling/sampling.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

CameraStrata::CameraStrata(RenderConfig const &config) {
  if (config.sample_per_pixel <= 0)
    throw std::invalid_argument("Render sample_per_pixel must be positive");
  rows_ = int(std::sqrt(config.sample_per_pixel));
  count_ = config.sampler == SamplerMode::Legacy ? rows_ * rows_
                                                : config.sample_per_pixel;
  columns_ = count_ / rows_;
  // The first N % rows rows each get one extra sample.
  wideRowSamples_ = (count_ % rows_) * (columns_ + 1);
}

CameraSample CameraStrata::sample(Sampler &sampler, int x, int y, int index,
                                  bool defocus) const {
  if (index < 0 || index >= count_)
    throw std::out_of_range("Camera sample index");
  sampler.startPixelSample(x, y, index);
  const double u = sampler.next1D();
  const double v = sampler.next1D();
  const bool wide = index < wideRowSamples_;
  const int width = columns_ + wide;
  const int column = (wide ? index : index - wideRowSamples_) % width;
  const double inverseWidth = 1.0 / width;
  CameraSample sample;
  sample.filmX = x + ((column + u) * inverseWidth - 0.5);
  if (count_ == rows_ * rows_) {
    // Preserve M1 floating-point evaluation order for square grids.
    sample.filmY = y + ((index / rows_ + v) * inverseWidth - 0.5);
  } else {
    // C cells in a row: height C/N and width 1/C give each area 1/N.
    const int first = index - column;
    sample.filmY = y + ((first + v * width) / count_ - 0.5);
  }
  if (defocus) {
    const vec3 disk = sampleUnitDisk(sampler);
    sample.lensU = disk.x;
    sample.lensV = disk.y;
  }
  sample.time = sampler.next1D();
  return sample;
}

void render(RenderConfig const &config, Scene const &scene, Camera const &camera,
            LegacySurfaceIntegrator const &integrator, Film &film) {
  if (config.width != camera.imageWidth() ||
      film.width() != camera.imageWidth() ||
      film.height() != camera.imageHeight()) {
    throw std::invalid_argument("Render configuration does not match camera "
                                "or film dimensions");
  }
  const CameraStrata strata(config);
  Sampler sampler(config.seed, config.sampler);
  std::clog << "Sampler: "
            << (config.sampler == SamplerMode::Legacy ? "legacy" : "stratified")
            << ", requested spp: " << config.sample_per_pixel
            << ", actual spp: " << strata.count() << '\n';

  for (int y = 0; y < camera.imageHeight(); y++) {
    std::clog << "\rScanlines remaining: " << camera.imageHeight() - y << "    "
              << std::flush;
    for (int x = 0; x < camera.imageWidth(); x++) {
      for (int i = 0; i < strata.count(); ++i) {
        const CameraSample sample =
            strata.sample(sampler, x, y, i, camera.defocus_angle > 0);
        const Ray ray = camera.generateRay(sample);
        film.addSample(x, y, integrator.Li(ray, scene, sampler));
      }
    }
  }

  std::clog << "\rDone                              \n";
}
