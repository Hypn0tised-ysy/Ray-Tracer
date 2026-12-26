#ifndef CONSTANT_MEDIUM_H
#define CONSTANT_MEDIUM_H

#include "geometry/aabb.h"
#include "core/color.h"
#include "core/common.h"
#include "geometry/hittable.h"
#include "core/interval.h"
#include "shading/material.h"
#include "core/ray.h"
#include "sampling/sampler.h"
#include "core/vec3.h"
#include <cmath>
#include <memory>
class constant_medium : public hittable {
public:
  // Legacy probe only: the caller owns the random stream and must keep it
  // alive for the medium's lifetime. Surface intersection stays deterministic.
  constant_medium(shared_ptr<hittable> _boundary, double density,
                  shared_ptr<texture> tex, Sampler &sampler)
      : boundary(_boundary), negative_inverse_density(-1 / density),
        phase_function(make_shared<isotropic>(tex)), sampler(sampler) {}
  constant_medium(shared_ptr<hittable> _boundary, double density,
                  color3 const &albedo, Sampler &sampler)
      : boundary(_boundary), negative_inverse_density(-1 / density),
        phase_function(make_shared<isotropic>(albedo)), sampler(sampler) {}
  bool hit(const Ray &ray, interval ray_range,
           hit_record &record, HitMode = HitMode::Raw) const override {
    hit_record rec1, rec2;

    if (!boundary->hit(ray, interval::Universe, rec1))
      return false;
    if (!boundary->hit(
            ray, interval(rec1.factorOfDirection + 0.0001, INFINITY_DOUBLE),
            rec2))
      return false;

    if (rec1.factorOfDirection < ray_range.min)
      rec1.factorOfDirection = ray_range.min;
    if (rec2.factorOfDirection > ray_range.max)
      rec2.factorOfDirection = ray_range.max;
    if (rec1.factorOfDirection < 0)
      rec1.factorOfDirection = 0;
    if (rec1.factorOfDirection > rec2.factorOfDirection) // 真会有这种情况吗=-=
      return false;

    double ray_length = ray.getDirection().norm();
    double distance_inside_boundary =
        (rec2.factorOfDirection - rec1.factorOfDirection) * ray_length;
    double hit_distance = negative_inverse_density *
                          std::log(sampler.nextOpen1D());

    if (hit_distance > distance_inside_boundary)
      return false;

    record.factorOfDirection =
        rec1.factorOfDirection + hit_distance / ray_length;
    record.frontFace = true;
    record.hitPoint = ray.at(record.factorOfDirection);
    record.normalAgainstRay =
        vec3(1, 0, 0); // 这个值似乎不重要，毕竟散射方向是随机的
    record.material = phase_function;

    return true;
  }

  aabb bounding_box() const override { return boundary->bounding_box(); };

private:
  std::shared_ptr<hittable> boundary;
  double negative_inverse_density;
  shared_ptr<Material> phase_function;
  Sampler &sampler;
};

#endif