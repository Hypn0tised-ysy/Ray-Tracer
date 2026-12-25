#ifndef RENDER_H
#define RENDER_H

#include "camera/camera.h"
#include "render/film.h"
#include "integrators/legacy_surface_integrator.h"
#include "render/render_config.h"
#include "scene/scene.h"

// Equal-area pixel strata. Legacy retains the M1 square budget; the new
// mode covers the full pixel with exactly the requested number of strata.
class CameraStrata {
public:
  explicit CameraStrata(RenderConfig const &config);
  int count() const { return count_; }
  CameraSample sample(Sampler &sampler, int x, int y, int index,
                      bool defocus) const;

private:
  int count_, rows_, columns_, wideRowSamples_;
};

void render(RenderConfig const &config, Scene const &scene, Camera const &camera,
            LegacySurfaceIntegrator const &integrator, Film &film);

#endif // RENDER_H
