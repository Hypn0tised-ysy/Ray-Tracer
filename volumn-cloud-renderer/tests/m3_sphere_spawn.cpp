#include "geometry/bvh.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "integrators/surface_path_integrator.h"
#include "scene/scene.h"
#include "test_check.h"

#include <cmath>
#include <memory>

namespace {

const color3 white(1, 1, 1);
const vec3 z(0, 0, 1);
const vec3 offset(0.1, -0.3, 0.7);
const double angle = 33;

Scene skySphere(std::shared_ptr<Material> material) {
  Scene scene;
  scene.background = white;
  scene.world.add(make_shared<sphere>(point3(), 1, material));
  return scene;
}

bool matches(color3 value, double expected) {
  return (value - expected * white).norm() < 1e-11;
}

point3 movingCenter(double time) {
  const double x = 2 * time - 1;
  const double theta = degrees_to_radians(angle);
  return offset + vec3(x * std::cos(theta), 0, -x * std::sin(theta));
}

} // namespace

int main() {
  auto matte = make_shared<lambertian>(white);
  auto glass = make_shared<dielectric>(1.0);
  Scene direct = skySphere(matte);
  direct.background = color3();
  direct.addDistantLight(-z, PI * white);
  const Scene diffuse = skySphere(matte);
  const Scene mirror = skySphere(make_shared<metal>(white, 0));
  const Scene clear = skySphere(glass);
  Scene moving;
  moving.background = white;
  auto ball = make_shared<sphere>(point3(-1, 0, 0), point3(1, 0, 0), 1, glass);
  auto instance = make_shared<translate>(make_shared<rotate_y>(ball, angle), offset);
  moving.world.add(instance);

  const SurfacePathIntegrator depth2(2), depth3(3);
  Sampler sampler(123);
  const Ray minimal(point3(0.1, 0, -50), z);
  const color3 lit = depth2.Li(minimal, direct, sampler);
  const color3 sky = depth2.Li(minimal, diffuse, sampler);
  const color3 specular = depth2.Li(minimal, mirror, sampler);
  std::cout << "minimal: direct=" << lit.x << " diffuse=" << sky.x
            << " mirror=" << specular.x << '\n';

  const int count = 10000;
  int failures = 0;
  for (double distance : {10.0, 20.0, 50.0}) {
    int wrong = 0;
    for (int i = 0; i < count; ++i) {
      const vec3 d = unit_vector(vec3((i + 0.5) * 0.95 / count, 0, distance));
      const Ray ray(-distance * z, d);
      // The chord half-length follows from the impact parameter D * d.x.
      // Evaluate -n.z analytically, without using the renderer's root solver.
      const double b = distance * d.x;
      const double expected = b * d.x + d.z * std::sqrt(1 - b * b);
      wrong += !matches(depth2.Li(ray, direct, sampler), expected);
    }
    std::cout << "D=" << distance << " directional errors=" << wrong << '\n';
    failures += wrong;
  }

  int diffuseErrors = 0, mirrorErrors = 0, glassErrors = 0, movingErrors = 0;
  int earlyEscape = 0, movingEarlyEscape = 0;
  for (int i = 0; i < count; ++i) {
    const double time = (i + 0.5) / count;
    const vec3 d = unit_vector(vec3(0.95 * time, 0, 50));
    const Ray ray(-50 * z, d, time);
    const Ray transformed(movingCenter(time) - 50 * z, d, time);
    sampler.startPixelSample(i, 0, 0);
    diffuseErrors += !matches(depth2.Li(ray, diffuse, sampler), 1);
    mirrorErrors += !matches(depth2.Li(ray, mirror, sampler), 1);
    // IOR=1 removes Fresnel randomness. Both interfaces must be visited:
    // depth 2 ends at the exit surface; depth 3 reaches the sky.
    earlyEscape += !matches(depth2.Li(ray, clear, sampler), 0);
    movingEarlyEscape += !matches(depth2.Li(transformed, moving, sampler), 0);
    glassErrors += !matches(depth3.Li(ray, clear, sampler), 1);
    movingErrors += !matches(depth3.Li(transformed, moving, sampler), 1);
  }
  std::cout << "sky errors: diffuse=" << diffuseErrors << " mirror=" << mirrorErrors
            << " glass=" << glassErrors << " moving=" << movingErrors
            << " early escapes=" << earlyEscape << ',' << movingEarlyEscape << '\n';
  CHECK(matches(lit, std::sqrt(0.99)) && matches(sky, 1) && matches(specular, 1));
  CHECK(failures == 0 && diffuseErrors == 0 && mirrorErrors == 0);
  CHECK(glassErrors == 0 && movingErrors == 0);
  CHECK(earlyEscape == 0 && movingEarlyEscape == 0);

  // Keep the raw hit for Legacy. Refinement changes the surface point, not
  // t, even through a BVH and rigid transforms with a non-unit ray.
  const interval range(0, Infinity_double);
  hit_record raw, refined;
  CHECK(direct.world.hit(minimal, range, raw));
  CHECK(direct.world.hit(minimal, range, refined, HitMode::RefineSurface));
  CHECK(raw.factorOfDirection == refined.factorOfDirection);
  CHECK((raw.hitPoint - minimal.at(raw.factorOfDirection)).norm() == 0);
  CHECK(std::abs(refined.hitPoint.norm() - 1) < 1e-15);
  CHECK(std::abs(refined.normalAgainstRay.norm() - 1) < 1e-15);
  CHECK((refined.normalAgainstRay - refined.hitPoint).norm() < 1e-15);

  // The second child is closer. Verify both BVH branches pass the query
  // mode and the same record can subsequently hold an ordinary planar hit.
  hittable_list pair;
  auto plane = make_shared<quad>(point3(-4, -4, 5), vec3(8, 0, 0),
                                 vec3(0, 8, 0), matte);
  pair.add(plane);
  pair.add(instance);
  bvh_node tree(pair);
  bvh_node leaf{hittable_list(instance)};
  for (double time : {0.0, 0.25, 0.75, 1.0}) {
    const point3 c = movingCenter(time);
    const Ray ray(c + point3(0.1, 0, -50), 7 * z, time);
    CHECK(tree.hit(ray, range, raw));
    for (const bvh_node *node : {&leaf, &tree}) {
      CHECK(node->hit(ray, range, refined, HitMode::RefineSurface));
      CHECK(refined.primitive == ball.get() && refined.frontFace);
      CHECK(refined.factorOfDirection == raw.factorOfDirection);
      CHECK(std::abs((refined.hitPoint - c).norm() - 1) < 1e-15);
      CHECK(std::abs(refined.normalAgainstRay.norm() - 1) < 1e-15);
      CHECK((refined.hitPoint - c - refined.normalAgainstRay).norm() < 1e-15);
    }
    CHECK(plane->hit(ray, range, refined, HitMode::RefineSurface));
    CHECK(refined.primitive == plane.get());
    CHECK((refined.hitPoint - ray.at(refined.factorOfDirection)).norm() == 0);
    CHECK((refined.normalAgainstRay + z).norm() == 0);
  }

  // A non-unit radius must not be lost when normalizing the radial vector.
  sphere large(point3(2, 3, 4), 2.5, glass);
  CHECK(large.hit(Ray(point3(2.25, 3, -121), z), range, refined,
                  HitMode::RefineSurface));
  CHECK(std::abs((refined.hitPoint - point3(2, 3, 4)).norm() - 2.5) < 1e-15);

  // Increasing tMin or the origin offset would tunnel through these blockers.
  const Ray straight(-5 * z, z);
  for (double gap : {1e-4, 1e-7, 1e-10}) {
    Scene close = skySphere(matte);
    close.background = color3();
    close.addDistantLight(vec3(1, 0, -1), PI * std::sqrt(2.0) * white);
    CHECK(matches(depth2.Li(straight, close, sampler), 1));
    close.world.add(make_shared<quad>(point3(gap / 2, -0.1, -1 - gap),
                                      vec3(gap, 0, 0), vec3(0, 0.2, 0), matte));
    CHECK(matches(depth2.Li(straight, close, sampler), 0));
  }
}
