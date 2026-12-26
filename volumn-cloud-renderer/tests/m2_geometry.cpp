#include "geometry/bvh.h"
#include "geometry/quad.h"
#include "sampling/sampling.h"
#include "geometry/sphere.h"
#include "test_check.h"

#include <cmath>
#include <limits>
#include <stdexcept>

class CountedSphere : public sphere {
public:
  CountedSphere() : sphere(point3(), 1, nullptr) {}
  mutable int calls = 0;
  bool hit(const Ray &r, interval range, hit_record &record,
           HitMode mode = HitMode::Raw) const override {
    ++calls;
    return sphere::hit(r, range, record, mode);
  }
};

int main() {
  const aabb bounds(point3(0, 0, 0), point3(1, 1, 1));
  const interval range(0, 10);
  for (double d : {0.0, -0.0}) {
    for (double x : {0.0, 0.5, 1.0})
      for (double y : {0.0, 0.5, 1.0}) {
        CHECK(bounds.hit(Ray(point3(x, y, -1), vec3(d, d, 1)), range));
        CHECK(bounds.hit(Ray(point3(x, y, 2), vec3(d, d, -2)), range));
      }
    for (double x : {-0.01, 1.01})
      CHECK(!bounds.hit(Ray(point3(x, 0, -1), vec3(d, d, 1)), range));
  }
  const Ray parallel(point3(0, 0, -1), vec3(0, 0, 1));
  CHECK(bounds.hit(parallel, interval(1, 1)));
  CHECK(!bounds.hit(parallel, interval(0, 0.99)));
  CHECK(!bounds.hit(parallel, interval::Empty));
  CHECK(!aabb::Empty_bbox.hit(parallel, range));
  CHECK(bounds.hit(Ray(point3(0, 0, -1),
                       vec3(std::numeric_limits<double>::denorm_min(), 0, 1)),
                   range));
  try {
    bounds.get_axis_interval(-1);
    CHECK(false);
  } catch (std::out_of_range const &) {
  }

  hit_record record;
  hittable_list world;
  bvh_node empty(world);
  CHECK(!empty.hit(parallel, range, record));
  CHECK(world.pdf_value(point3(), vec3(1, 0, 0)) == 0);
  Sampler sampler(771);
  try {
    world.random(point3(), sampler);
    CHECK(false);
  } catch (std::logic_error const &) {
  }
  auto counted = make_shared<CountedSphere>();
  world.add(counted);
  bvh_node leaf(world);
  CHECK(leaf.hit(Ray(point3(0, 0, -2), vec3(0, 0, 1)), range, record));
  CHECK(counted->calls == 1);
  CHECK(!leaf.hit(Ray(point3(0.9, 0.9, -2), vec3(0, 0, 1)), range, record));
  CHECK(counted->calls == 2);
  world.clear();
  CHECK(!world.bounding_box().hit(parallel, range));

  auto moving = make_shared<sphere>(point3(5, 3, 2), point3(-3, -1, 0), 1,
                                    nullptr);
  world.add(moving);
  const aabb swept = world.bounding_box();
  CHECK(swept.x_interval.min == -4 && swept.x_interval.max == 6);
  CHECK(swept.y_interval.min == -2 && swept.y_interval.max == 4);
  CHECK(swept.z_interval.min == -1 && swept.z_interval.max == 3);
  bvh_node motion(world);
  for (double t : {0.0, 0.5, 1.0}) {
    point3 center = point3(5, 3, 2) + t * vec3(-8, -4, -2);
    Ray ray(center + vec3(0.6, 0, -3), vec3(0, 0, 2), t);
    CHECK(motion.hit(ray, range, record));
    CHECK(std::abs(record.factorOfDirection - 1.1) < 1e-12);
  }

  world.clear();
  world.add(make_shared<sphere>(point3(9, 0, 0), 1, nullptr));
  CHECK(world.bounding_box().x_interval.min == 8);
  world.clear();
  world.add(moving);
  world.add(make_shared<sphere>(point3(0, 0, 0), 1.6, nullptr));
  world.add(make_shared<sphere>(point3(-4, 2, 0), 1.2, nullptr));
  world.add(make_shared<quad>(point3(-6, -3, 4), vec3(12, 0, 0),
                              vec3(0, 8, 0), nullptr));
  bvh_node tree(world);
  int hits = 0;
  for (int i = 0; i < 20000; ++i) {
    const point3 origin = 7 * sampleSignedCube(sampler) + vec3(0, 0, -10);
    const point3 target = 6 * sampleSignedCube(sampler);
    const vec3 direction = (0.1 + sampler.next1D()) * (target - origin);
    const Ray ray(origin, direction, sampler.next1D());
    hit_record a, b;
    const bool direct = world.hit(ray, range, a);
    CHECK(direct == tree.hit(ray, range, b));
    if (direct) {
      ++hits;
      CHECK(std::abs(a.factorOfDirection - b.factorOfDirection) < 1e-12);
      CHECK((a.hitPoint - b.hitPoint).norm() < 1e-12);
      CHECK((a.normalAgainstRay - b.normalAgainstRay).norm() < 1e-12);
      CHECK(a.frontFace == b.frontFace);
    }
  }
  CHECK(hits > 1000 && hits < 19000);
  std::cout << "BVH/list matched 20000 rays; hits=" << hits << '\n';
}
