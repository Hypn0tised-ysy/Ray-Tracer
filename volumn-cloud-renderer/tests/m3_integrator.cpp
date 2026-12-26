#include "geometry/quad.h"
#include "integrators/legacy_surface_integrator.h"
#include "integrators/surface_path_integrator.h"
#include "scene/scene.h"
#include "render/render.h"
#include "test_check.h"
#include <algorithm>
#include <cmath>

namespace {
const vec3 n(0, 0, 1);
const color3 white(1, 1, 1);
const Ray primary(point3(0, 0, 0.5), -7 * n, 0.25);

Scene receiver(std::shared_ptr<Material> mat) {
  Scene s;
  s.world.add(make_shared<quad>(point3(-4, -4, 0), vec3(8, 0, 0),
                                vec3(0, 8, 0), mat));
  return s;
}

void addPanel(Scene &s) {
  s.addAreaLight(point3(-1, 1, 1), vec3(2, 0, 0), vec3(0, -2, 0), white);
}

bool near(color3 a, color3 b) { return (a - b).norm() < 1e-12; }
} // namespace

int main() {
  Sampler rng(42);
  SurfacePathIntegrator path(2);
  LegacySurfaceIntegrator legacy(2);
  const color3 rho(0.25, 0.75, 0.5), sky(2, 1, 0.5);
  Scene matte = receiver(make_shared<lambertian>(rho));
  CHECK(near(path.Li(primary, matte, rng), color3()));
  matte.background = sky;
  for (int i = 0; i < 256; ++i)
    CHECK(near(path.Li(primary, matte, rng), cwiseProduct(rho, sky)));
  CHECK(near(SurfacePathIntegrator(1).Li(primary, matte, rng), color3()));
  CHECK(near(SurfacePathIntegrator(0).Li(primary, matte, rng), color3()));

  const color3 sun(2, 3, 4);
  matte.addDistantLight(vec3(3, 0, 4), sun);
  const color3 direct = cwiseProduct(rho, sun) * (0.8 / PI);
  CHECK(near(path.Li(primary, matte, rng), direct + cwiseProduct(rho, sky)));
  matte.background = color3();
  CHECK(near(path.Li(primary, matte, rng), direct));
  matte.world.add(make_shared<sphere>(point3(0.6, 0, 0.8), 0.2,
                                       make_shared<lambertian>(white)));
  CHECK(near(path.Li(primary, matte, rng), color3()));

  // Two equally bright suns: each sample must include the inverse light PMF.
  Scene two = receiver(make_shared<lambertian>(rho));
  two.addDistantLight(vec3(3, 0, 4), sun);
  two.addDistantLight(vec3(-3, 0, 4), sun);
  CHECK(near(path.Li(primary, two, rng), 2 * direct));

  Scene mirror = receiver(make_shared<metal>(rho, 0));
  addPanel(mirror);
  CHECK(near(path.Li(primary, mirror, rng), rho));
  CHECK(near(path.Li(Ray(0.5 * n, 4 * n), mirror, rng), white));
  CHECK(near(path.Li(Ray(2 * n, -n), mirror, rng), color3()));

  // Transmitted radiance crosses a single air-to-glass interface. The
  // Fresnel branch is discrete; the light beyond it must not be suppressed.
  Scene glass = receiver(make_shared<dielectric>(1.5));
  glass.addAreaLight(point3(-1, -1, -1), vec3(2, 0, 0), vec3(0, 2, 0), white);
  int transmitted = 0;
  for (int i = 0; i < 1000; ++i) {
    const color3 L = path.Li(primary, glass, rng);
    CHECK(near(L, color3()) || near(L, white / 2.25));
    transmitted += L.x > 0;
  }
  CHECK(transmitted > 900 && transmitted < 1000);

  // A non-registered emitting quad is NOT represented by NEE. Compare
  // identical BSDF paths with/without an unrelated (back-facing) sun.
  Scene unlisted = receiver(make_shared<lambertian>(white));
  unlisted.world.add(make_shared<quad>(point3(-1, 1, 1), vec3(2, 0, 0),
                                      vec3(0, -2, 0), make_shared<diffuse_light>(white)));
  Scene withSun = unlisted;
  withSun.addDistantLight(-n, white);
  Sampler a(61), b(61);
  int seen = 0;
  for (int i = 0; i < 100; ++i) {
    const color3 L = path.Li(primary, unlisted, a);
    CHECK(near(L, path.Li(primary, withSun, b)));
    seen += L.x > 0;
  }
  CHECK(seen > 0);

  // Unit Lambertian, unit-radiance square of half-width 1 at height 1.
  // Integrate 1/[pi*(1+x^2+y^2)^2] over [-1,1]^2. This catches a missing
  // area Jacobian, occluding the emitter itself, and double-counting Le.
  Scene panel = receiver(make_shared<lambertian>(white));
  addPanel(panel);
  const double expected = 4 / (PI * std::sqrt(2.0)) * std::atan(1 / std::sqrt(2.0));
  const int count = 32768;
  const Integrator *algorithms[] = {&path, &legacy};
  for (const Integrator *algorithm : algorithms) {
    double sum = 0, sum2 = 0;
    for (int batch = 0; batch < 4; ++batch) {
      Sampler stream(421 + batch);
      for (int i = 0; i < count; ++i) {
        stream.startPixelSample(0, 0, i);
        const color3 L = algorithm->Li(primary, panel, stream);
        CHECK(L.x >= 0 && std::isfinite(L.x) && L.x == L.y && L.y == L.z);
        sum += L.x;
        sum2 += L.x * L.x;
      }
    }
    const double N = 4 * count;
    const double mean = sum / N;
    const double se = std::sqrt((sum2 / N - mean * mean) / (N - 1));
    std::cout << (algorithm == &path ? "NEE" : "Legacy") << " mean=" << mean
              << " expected=" << expected << " SE=" << se << '\n';
    CHECK(std::abs(mean - expected) <= 4 * se);
  }

  // Check the actual linear Film, before display encoding can hide NaNs.
  RenderConfig config;
  config.width = 24;
  config.sample_per_pixel = 16;
  config.sampler = SamplerMode::Stratified;
  for (bool sunScene : {false, true}) {
    const Camera camera = sunScene ? make_sun_camera(config)
                                   : make_cornell_box_camera(config);
    const Scene scene = sunScene ? make_sun_scene() : make_cornell_box_scene();
    Film film(camera.imageWidth(), camera.imageHeight());
    render(config, scene, camera, SurfacePathIntegrator(8), film);
    double peak = 0;
    for (int y = 0; y < film.height(); ++y)
      for (int x = 0; x < film.width(); ++x) {
        CHECK(film.sampleCount(x, y) == 16);
        const color3 L = film.mean(x, y);
        for (int c = 0; c < 3; ++c) {
          CHECK(std::isfinite(L[c]) && L[c] >= 0);
          peak = std::max(peak, L[c]);
        }
      }
    CHECK(peak > (sunScene ? 0.5 : 1.0));
  }
}
