#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "scene/scene.h"
#include "test_check.h"

int main() {
  Sampler rng(87);
  const point3 p;
  const vec3 n(0, 0, 1);
  const color3 white(1, 1, 1);
  auto matte = make_shared<lambertian>(white);
  Scene scene;
  scene.world.add(make_shared<quad>(point3(-1, -1, 0), vec3(2, 0, 0),
                                    vec3(0, 2, 0), matte));
  const LightSample sun = DistantLight(3 * n, white).sampleLi(p, rng);
  CHECK(scene.visibilityTr(p, n, sun, 0) == 1);
  scene.addAreaLight(point3(-1, 1, 2), vec3(2, 0, 0), vec3(0, -2, 0), white);
  for (int i = 0; i < 1000; ++i) {
    const auto s = scene.sampleLight(p, rng);
    CHECK(scene.visibilityTr(p, n, s, 0) == 1);
  }
  const auto target = scene.sampleLight(p, rng);
  scene.world.add(make_shared<quad>(point3(-2, -2, 2.001), vec3(4, 0, 0),
                                    vec3(0, 4, 0), matte));
  CHECK(scene.visibilityTr(p, n, target, 0) == 1);
  scene.world.add(make_shared<quad>(point3(-2, -2, 1.999), vec3(4, 0, 0),
                                    vec3(0, 4, 0), matte));
  CHECK(scene.visibilityTr(p, n, target, 0) == 0);

  Scene moving;
  moving.world.add(make_shared<sphere>(point3(2, 0, 1), point3(0, 0, 1),
                                       0.5, matte));
  CHECK(moving.visibilityTr(p, n, sun, 0) == 1);
  CHECK(moving.visibilityTr(p, n, sun, 1) == 0);
  CHECK(offsetOrigin(p, n, n).z > 0 && offsetOrigin(p, n, -n).z < 0);
}
