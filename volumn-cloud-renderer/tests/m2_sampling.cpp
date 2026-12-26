#include "integrators/legacy_surface_integrator.h"
#include "shading/material.h"
#include "render/render.h"
#include "sampling/sampling.h"
#include "test_check.h"

#include <cmath>
#include <cstdlib>
#include <stdexcept>

int main() {
  Sampler a(23), b(23), other(24);
  a.startPixelSample(8, 3, 7);
  const double reference = a.next1D();
  const double second = a.next1D();
  for (int i = 0; i < 1000; ++i)
    a.next1D();
  a.startPixelSample(8, 3, 8);
  CHECK(a.next1D() != reference);
  a.startPixelSample(8, 4, 7);
  CHECK(a.next1D() != reference);
  a.startPixelSample(9, 3, 7);
  CHECK(a.next1D() != reference);
  other.startPixelSample(8, 3, 7);
  CHECK(other.next1D() != reference);
  a.startPixelSample(8, 3, 7);
  CHECK(a.next1D() == reference);
  Sampler sceneStream(23);
  perlin_noise_texture texture(sceneStream);
  CHECK(a.next1D() == second);
  b.startPixelSample(8, 3, 7);
  CHECK(b.next1D() == reference && b.next1D() == second);

  // Interleave two Legacy instances; neither may perturb libc's global RNG.
  std::srand(11);
  Sampler legacy(11, SamplerMode::Legacy), replay(11, SamplerMode::Legacy);
  for (int i = 0; i < 1024; ++i) {
    const double expected = std::rand() / (RAND_MAX + 1.0);
    CHECK(legacy.next1D() == expected);
    CHECK(replay.next1D() == expected);
  }
  try {
    a.nextIndex(0);
    CHECK(false);
  } catch (std::invalid_argument const &) {
  }

  RenderConfig config;
  config.width = 2;
  config.sampler = SamplerMode::Stratified;
  Camera camera = make_cornell_box_camera(config);
  Scene empty;
  empty.background = color3(2, 0.5, 0.25);
  LegacySurfaceIntegrator integrator(2);
  for (int n : {1, 2, 3, 4, 5, 7, 9, 10, 32, 1000}) {
    config.sample_per_pixel = n;
    CameraStrata grid(config);
    CHECK(grid.count() == n);
    int first = 0;
    const int rows = int(std::sqrt(n));
    for (int row = 0; row < rows; ++row) {
      const int width = n / rows + (row < n % rows);
      for (int col = 0; col < width; ++col) {
        const CameraSample s = grid.sample(a, 2, 5, first + col, false);
        const double x = (s.filmX - 1.5) * width;
        const double y = (s.filmY - 4.5) * n;
        CHECK(col <= x && x < col + 1);
        CHECK(first <= y && y < first + width);
        CHECK(s.time >= 0 && s.time < 1 && s.lensU == 0 && s.lensV == 0);
      }
      first += width;
    }
    Film film(2, 2);
    render(config, empty, camera, integrator, film);
    for (int y = 0; y < 2; ++y)
      for (int x = 0; x < 2; ++x) {
        CHECK(film.sampleCount(x, y) == n);
        CHECK((film.mean(x, y) - empty.background).norm() < 1e-12);
      }
  }

  // Replay a real Cornell render in reverse pixel order. Consume unrelated
  // dimensions between paths; linear means must not depend on either change.
  config.width = 12;
  config.sample_per_pixel = 10;
  config.seed = 29;
  Camera cornellCamera = make_cornell_box_camera(config);
  Scene cornell = make_cornell_box_scene();
  LegacySurfaceIntegrator paths(8);
  Film forward(12, 12);
  render(config, cornell, cornellCamera, paths, forward);
  CameraStrata strata(config);
  Sampler reverse(config.seed, config.sampler);
  bool lit = false;
  for (int y = 11; y >= 0; --y)
    for (int x = 11; x >= 0; --x) {
      color3 sum;
      for (int i = 0; i < strata.count(); ++i) {
        reverse.next1D();
        const auto sample = strata.sample(reverse, x, y, i, false);
        sum += paths.Li(cornellCamera.generateRay(sample), cornell, reverse);
      }
      const color3 mean = sum / strata.count();
      CHECK((mean - forward.mean(x, y)).norm_square() == 0);
      lit = lit || mean.norm_square() > 0;
    }
  CHECK(lit);

  // The camera path itself must cover the entire unit disk in both modes.
  for (auto mode : {SamplerMode::Legacy, SamplerMode::Stratified}) {
    Sampler stream(103, mode);
    config.sampler = mode;
    config.sample_per_pixel = 1000000;
    CameraStrata grid(config);
    double sx = 0, sy = 0, sr2 = 0;
    int quadrants[4] = {};
    for (int i = 0; i < grid.count(); ++i) {
      const CameraSample s = grid.sample(stream, 0, 0, i, true);
      const double x = s.lensU, y = s.lensV;
      const double r2 = x * x + y * y;
      CHECK(r2 <= 1.0 + 1e-15);
      sx += x;
      sy += y;
      sr2 += r2;
      ++quadrants[2 * (x >= 0) + (y >= 0)];
      const double u = stream.nextOpen1D();
      CHECK(u > 0 && u < 1);
      CHECK(stream.nextIndex(7) < 7);
    }
    const double n = grid.count();
    std::cout << "lens mean=(" << sx / n << ',' << sy / n
              << ") E[r^2]=" << sr2 / n << '\n';
    // Four standard errors: Var(x)=Var(y)=1/4, Var(r^2)=1/12.
    CHECK(std::abs(sx) <= 4 * std::sqrt(n / 4));
    CHECK(std::abs(sy) <= 4 * std::sqrt(n / 4));
    CHECK(std::abs(sr2 - n / 2) <= 4 * std::sqrt(n / 12));
    for (int q : quadrants)
      CHECK(std::abs(q - n / 4) <= 4 * std::sqrt(n * 0.25 * 0.75));
  }

  // An empty light list must not be selected as a proposal. A diffuse
  // surface in a constant environment returns rho * L for every sample.
  Scene scene;
  scene.background = color3(2, 1, 0.5);
  auto matte = make_shared<lambertian>(color3(0.25, 0.5, 1));
  scene.world.add(make_shared<sphere>(point3(0, 0, 0), 1.0, matte));
  const Ray ray(point3(0, 0, -3), vec3(0, 0, 2));
  for (int i = 0; i < 100; ++i) {
    const auto L = integrator.Li(ray, scene, a);
    CHECK((L - color3(0.5, 0.5, 0.5)).norm() < 1e-12);
  }
}
