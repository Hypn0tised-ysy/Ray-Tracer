#include "geometry/quad.h"
#include "lights/light.h"
#include "scene/scene.h"
#include "test_check.h"

#include <cmath>

int main() {
  Sampler rng(101);
  const point3 p(0, 0, 0);
  const vec3 n(0, 0, 1);
  const color3 white(1, 1, 1);
  QuadAreaLight panel(point3(-1, 1, 2), vec3(2, 0, 0), vec3(0, -2, 0), white);
  CHECK(panel.pdfLi(p, n) == 1);
  CHECK(panel.pdfLi(p, -n) == 0 && panel.pdfLi(3 * n, -n) == 0);
  CHECK(panel.sampleLi(3 * n, rng).probability() == 0);
  for (int i = 0; i < 10000; ++i) {
    const auto s = panel.sampleLi(p, rng);
    CHECK(!s.isDelta() && std::abs(s.wi.norm() - 1) < 1e-12);
    CHECK((s.endpoint - s.distance * s.wi).norm() < 1e-12);
    CHECK(std::abs(s.pdf - s.distance * s.distance / (4 * s.wi.z)) < 1e-12);
    CHECK(std::abs(panel.pdfLi(p, s.wi) - s.pdf) < 1e-12);
  }
  const point3 grazing(0, 0, 2 - 1e-10);
  const auto edge = panel.sampleLi(grazing, rng);
  CHECK(edge.pdf > 0 && edge.wi.z < 1e-8);
  CHECK(std::abs(panel.pdfLi(grazing, edge.wi) / edge.pdf - 1) < 1e-10);
  DistantLight sun(7 * n, white);
  const auto d = sun.sampleLi(p, rng);
  CHECK(d.isDelta() && d.mass == 1 && d.pdf == 0 && std::isinf(d.distance));
  CHECK((d.wi - n).norm() == 0 && sun.pdfLi(p, d.wi) == 0);
  UniformInfiniteLight sky(white);
  const auto e = sky.sampleLi(p, rng);
  CHECK(!e.isDelta() && std::isinf(e.distance));
  CHECK(std::abs(e.pdf * 4 * PI - 1) < 1e-12);
  CHECK((sky.Le(e.wi) - e.Li).norm() == 0);
  try {
    DistantLight invalid(vec3(), white);
    CHECK(false);
  } catch (const std::invalid_argument &) {
  }

  Scene scene;
  CHECK(scene.sampleLight(p, rng).probability() == 0);
  scene.addAreaLight(point3(-1, 1, 2), vec3(2, 0, 0), vec3(0, -2, 0), white);
  CHECK(scene.world.objects[0] == scene.lights.objects[0]);
  scene.addDistantLight(n, white);
  int delta = 0;
  for (int i = 0; i < 20000; ++i) {
    const LightSample s = scene.sampleLight(p, rng);
    CHECK(s.selectionPMF == 0.5);
    CHECK(s.probability() == 0.5 * (s.isDelta() ? 1 : s.pdf));
    delta += s.isDelta();
  }
  CHECK(std::abs(delta - 10000) < 4 * std::sqrt(5000.0));
  std::cout << "distant selected=" << delta << "/20000\n";
}
