#include "camera/camera.h"
#include "camera/camera_sample.h"
#include "render/film.h"
#include "integrators/legacy_surface_integrator.h"
#include "render/render.h"
#include "render/render_config.h"
#include "scene/scene.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool near(double a, double b, double eps = 1e-12) {
  return std::fabs(a - b) <= eps;
}

bool near_vec(vec3 const &a, vec3 const &b, double eps = 1e-12) {
  return near(a.x, b.x, eps) && near(a.y, b.y, eps) && near(a.z, b.z, eps);
}

int fail(const char *message) {
  std::cerr << "FAIL: " << message << "\n";
  return 1;
}

} // namespace

int main() {
  Film film(2, 1);
  film.addSample(0, 0, color3(0.25, 0.0, 0.5));
  film.addSample(0, 0, color3(0.75, 0.0, 0.5));

  if (film.sampleCount(0, 0) != 2)
    return fail("Film sample count");
  if (!near_vec(film.mean(0, 0), color3(0.5, 0.0, 0.5)))
    return fail("Film linear mean should not apply gamma");
  if (!near_vec(film.mean(1, 0), color3(0.0, 0.0, 0.0)))
    return fail("Unsampled Film pixel should have zero mean");

  std::ostringstream ppm;
  film.writePPM(ppm);
  if (ppm.str() != "P3\n2 1\n255\n181 0 181\n0 0 0\n")
    return fail("Film PPM display encoding");

  Camera camera;
  camera.aspect_ratio = 1.0;
  camera.image_width = 2;
  camera.vFov = 90.0;
  camera.lookfrom = point3(0, 0, 0);
  camera.lookat = point3(0, 0, -1);
  camera.up = vec3(0, 1, 0);
  camera.focus_distance = 1.0;
  camera.defocus_angle = 0.0;
  camera.initialize();

  if (camera.imageWidth() != 2 || camera.imageHeight() != 2)
    return fail("Camera initialization");

  CameraSample center;
  center.filmX = 0.5;
  center.filmY = 0.5;
  center.time = 0.25;
  Ray centerRay = camera.generateRay(center);
  if (!near_vec(centerRay.getOrigin(), point3(0, 0, 0)))
    return fail("Camera center ray origin");
  if (!near_vec(centerRay.getDirection(), vec3(0, 0, -1)))
    return fail("Camera center ray direction");
  if (!near(centerRay.getTime(), 0.25))
    return fail("Camera sample time propagation");

  CameraSample topLeft;
  topLeft.filmX = 0.0;
  topLeft.filmY = 0.0;
  Ray topLeftRay = camera.generateRay(topLeft);
  if (!near_vec(topLeftRay.getDirection(), vec3(-0.5, 0.5, -1.0)))
    return fail("Camera primary ray projection");

  CameraSample bottomRight;
  bottomRight.filmX = 1.0;
  bottomRight.filmY = 1.0;
  Ray bottomRightRay = camera.generateRay(bottomRight);
  if (!near_vec(bottomRightRay.getDirection(), vec3(0.5, -0.5, -1.0)))
    return fail("Camera primary ray projection");

  camera.defocus_angle = 90.0;
  camera.initialize();
  CameraSample lens;
  lens.filmX = 0.0;
  lens.filmY = 0.0;
  lens.lensU = 0.5;
  lens.lensV = -0.25;
  Ray lensRay = camera.generateRay(lens);
  if (!near_vec(lensRay.getOrigin(), point3(0.5, -0.25, 0.0)))
    return fail("Camera lens sample position");
  if (!near_vec(lensRay.getDirection(), vec3(-1.0, 0.75, -1.0)))
    return fail("Camera lens ray direction");

  Scene scene;
  scene.background = color3(0.25, 0.5, 0.75);
  Sampler sampler(1);
  LegacySurfaceIntegrator integrator(1);
  const Ray primary(point3(0, 0, 0), vec3(0, 0, -1));
  color3 mirrored = integrator.Li(primary, scene, sampler);
  if (!near_vec(mirrored, scene.background))
    return fail("LegacySurfaceIntegrator background");

  LegacySurfaceIntegrator zeroDepth(0);
  if (!near_vec(zeroDepth.Li(primary, scene, sampler), color3(0, 0, 0)))
    return fail("LegacySurfaceIntegrator depth boundary");

  Camera renderCamera;
  renderCamera.aspect_ratio = 1.0;
  renderCamera.image_width = 2;
  renderCamera.vFov = 90.0;
  renderCamera.lookfrom = point3(0, 0, 0);
  renderCamera.lookat = point3(0, 0, -1);
  renderCamera.up = vec3(0, 1, 0);
  renderCamera.focus_distance = 1.0;
  renderCamera.defocus_angle = 0.0;
  renderCamera.initialize();

  Scene constantScene;
  constantScene.background = color3(0.25, 0.5, 0.75);
  LegacySurfaceIntegrator renderIntegrator(1);
  const int requestedSpp[] = {4, 9, 10};
  const int expectedSamples[] = {4, 9, 9};
  for (int caseIndex = 0; caseIndex < 3; ++caseIndex) {
    RenderConfig config;
    config.width = renderCamera.imageWidth();
    config.sample_per_pixel = requestedSpp[caseIndex];
    config.max_depth = 1;
    config.seed = 1;

    Film independentFilm(renderCamera.imageWidth(), renderCamera.imageHeight());
    render(config, constantScene, renderCamera, renderIntegrator,
           independentFilm);

    for (int y = 0; y < independentFilm.height(); ++y) {
      for (int x = 0; x < independentFilm.width(); ++x) {
        if (independentFilm.sampleCount(x, y) != expectedSamples[caseIndex])
          return fail("Renderer sample budget does not follow RenderConfig");
        if (!near_vec(independentFilm.mean(x, y), constantScene.background))
          return fail("Rendered linear mean changed with requested spp");
      }
    }
  }

  std::cout << "M1 Film, CameraSample, and render contract checks passed\n";
  return 0;
}
