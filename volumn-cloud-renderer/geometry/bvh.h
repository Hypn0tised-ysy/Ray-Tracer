#ifndef BVH_H
#define BVH_H

#include "geometry/aabb.h"
#include "geometry/hittable.h"
#include "geometry/hittable_list.h"
#include "core/interval.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <vector>

class bvh_node : public hittable {
public:
  bvh_node(hittable_list hittable_list)
      : bvh_node(hittable_list.objects, 0, hittable_list.objects.size()){};
  bvh_node(std::vector<std::shared_ptr<hittable>> &objects, size_t start,
           size_t end) {
    if (start > end || end > objects.size())
      throw std::out_of_range("Invalid BVH construction range");
    bbox = aabb::Empty_bbox;
    if (start == end)
      return;

    for (size_t ith_object = start; ith_object < end; ith_object++) {
      aabb ith_bbox = objects[ith_object]->bounding_box();
      bbox = aabb(bbox, ith_bbox);
    }

    int longest = bbox.longest_axis();

    auto comparator = (longest == 0)
                          ? box_x_compare
                          : ((longest == 1) ? box_y_compare : box_z_compare);

    size_t object_span = end - start;

    if (object_span == 1) {
      left = objects[start];
    } else if (object_span == 2) {
      left = objects[start];
      right = objects[start + 1];
    } else {
      std::sort(objects.begin() + start, objects.begin() + end, comparator);
      auto mid = start + object_span / 2;
      left = std::make_shared<bvh_node>(objects, start, mid);
      right = std::make_shared<bvh_node>(objects, mid, end);
    }
  };

  bool hit(const Ray &ray_in, interval ray_range, hit_record &record,
           HitMode mode = HitMode::Raw) const override {
    if (!left || !bbox.hit(ray_in, ray_range))
      return false;

    bool hit_left = left->hit(ray_in, ray_range, record, mode);
    if (!right)
      return hit_left;
    bool hit_right =
        right->hit(ray_in,
                   hit_left ? interval(ray_range.min, record.factorOfDirection)
                            : ray_range,
                   record, mode);

    return hit_left || hit_right;
  }

  virtual aabb bounding_box() const override { return bbox; };

private:
  aabb bbox;
  shared_ptr<hittable> left, right;

  static bool box_compare(const shared_ptr<hittable> &a,
                          const shared_ptr<hittable> &b, int ith_axis) {
    auto a_bbox = a->bounding_box();
    auto b_bbox = b->bounding_box();
    return a_bbox.get_axis_interval(ith_axis).min <
           b_bbox.get_axis_interval(ith_axis).min;
  }
  static bool box_x_compare(const shared_ptr<hittable> &a,
                            const shared_ptr<hittable> &b) {
    return box_compare(a, b, 0);
  }
  static bool box_y_compare(const shared_ptr<hittable> &a,
                            const shared_ptr<hittable> &b) {
    return box_compare(a, b, 1);
  }
  static bool box_z_compare(const shared_ptr<hittable> &a,
                            const shared_ptr<hittable> &b) {
    return box_compare(a, b, 2);
  }
};

#endif // BVH_H