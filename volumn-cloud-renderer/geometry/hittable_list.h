#ifndef HITTABLE_LIST_H
#define HITTABLE_LIST_H

#include "geometry/aabb.h"
#include "geometry/hittable.h"
#include "core/interval.h"
#include "core/common.h"
#include "core/vec3.h"
#include "core/ray.h"

#include <stdexcept>
#include <memory>
#include <vector>

using std::make_shared;
using std::shared_ptr;

class hittable_list : public hittable {
public:
  std::vector<shared_ptr<hittable>> objects;

  hittable_list() {}
  hittable_list(shared_ptr<hittable> object) { add(object); }

  void clear() {
    objects.clear();
    bbox = aabb::Empty_bbox;
  }

  void add(shared_ptr<hittable> object) {
    objects.push_back(object);
    bbox = aabb(bbox, object->bounding_box());
  }

  bool hit(Ray const &ray, interval ray_range,
           hit_record &record, HitMode mode = HitMode::Raw) const override {
    hit_record temp_record;
    bool hit_anything = false;
    for (const auto &object : objects) {
      if (object->hit(ray, ray_range, temp_record, mode)) {
        hit_anything = true;
        ray_range.max = temp_record.factorOfDirection;
        record = temp_record;
      }
    }
    return hit_anything;
  }

  double pdf_value(point3 const &origin, vec3 const &direction) const override {
    if (objects.empty())
      return 0.0;
    auto weight = 1.0 / objects.size();
    auto sum = 0.0;

    for (auto const &object : objects) {
      sum += weight * object->pdf_value(origin, direction);
    }

    return sum;
  }

  vec3 random(point3 const &origin, Sampler &sampler) const override {
    if (objects.empty())
      throw std::logic_error("Cannot generate a direction from an empty list");
    if (objects.size() > UINT32_MAX)
      throw std::length_error("Too many sampling targets");
    const auto index = sampler.nextIndex(static_cast<std::uint32_t>(objects.size()));
    return objects[index]->random(origin, sampler);
  }

  aabb bounding_box() const override { return bbox; }

private:
  aabb bbox;
};

#endif // HITTABLE_LIST_H