#ifndef RENDER_H
#define RENDER_H

#include "camera.h"
#include "film.h"
#include "legacy_surface_integrator.h"
#include "render_config.h"
#include "scene.h"

void render(RenderConfig const &config, Scene const &scene, Camera const &camera,
            LegacySurfaceIntegrator const &integrator, Film &film);

#endif // RENDER_H
