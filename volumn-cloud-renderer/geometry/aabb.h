#ifndef AABB_H
#define AABB_H

#include "core/interval.h"
#include "core/ray.h"
#include "core/vec3.h"
#include <algorithm>
#include <stdexcept>
class aabb {
public:
  interval x_interval, y_interval, z_interval;

  aabb() {}
  aabb(interval const &x_interval, interval const &y_interval,
       interval const &z_interval)
      : x_interval(x_interval), y_interval(y_interval), z_interval(z_interval) {
    pad_to_minimum(); // 防止aabb体积为0，这样会导致除以0的数值错误
  }
  aabb(point3 const &p1, point3 const &p2) {
    x_interval = interval(std::fmin(p1.x, p2.x), std::fmax(p1.x, p2.x));
    y_interval = interval(std::fmin(p1.y, p2.y), std::fmax(p1.y, p2.y));
    z_interval = interval(std::fmin(p1.z, p2.z), std::fmax(p1.z, p2.z));
    pad_to_minimum();
  }
  aabb(aabb const &a, aabb const &b) {
    x_interval = interval(a.x_interval, b.x_interval);
    y_interval = interval(a.y_interval, b.y_interval);
    z_interval = interval(a.z_interval, b.z_interval);
    pad_to_minimum();
  }

  const interval &get_axis_interval(int ith_axis_interval) const {
    switch (ith_axis_interval) {
    case 0:
      return x_interval;
    case 1:
      return y_interval;
    case 2:
      return z_interval;
    default:
      throw std::out_of_range("AABB axis must be 0, 1 or 2");
    }
  }

  int longest_axis() const {
    auto lx = x_interval.length();
    auto ly = y_interval.length();
    auto lz = z_interval.length();
    return lx > ly ? (lx > lz ? 0 : 2) : (ly > lz ? 1 : 2);
  }

  bool hit(Ray const &ray, interval hit_range) const {
    if (hit_range.min > hit_range.max)
      return false;
    for (int axis = 0; axis < 3; ++axis) {
      const interval &slab = get_axis_interval(axis);
      if (slab.min > slab.max)
        return false;
      const double origin = ray.getOrigin()[axis];
      const double d = ray.getDirection()[axis];
      if (d == 0.0) { // Both signs of zero, including origins on a face.
        if (!slab.contain(origin))
          return false;
        continue;
      }

      // Clip the original t interval; d need not have unit length. Dividing
      // directly also avoids 0 * infinity for subnormal nonzero components.
      double t0 = (slab.min - origin) / d;
      double t1 = (slab.max - origin) / d;
      if (t0 > t1)
        std::swap(t0, t1);
      hit_range.min = std::max(hit_range.min, t0);
      hit_range.max = std::min(hit_range.max, t1);
      if (hit_range.min > hit_range.max)
        return false;
    }
    return true;
  }

  static const aabb Empty_bbox;
  static const aabb Universe_bbox;

private:
  void pad_to_minimum() {
    double delta = 0.0001;
    if (x_interval.length() < delta)
      x_interval = x_interval.expand(delta);
    if (y_interval.length() < delta)
      y_interval = y_interval.expand(delta);
    if (z_interval.length() < delta)
      z_interval = z_interval.expand(delta);
  }
};

inline aabb operator+(aabb const &a, vec3 const &offset) {
  return aabb(a.x_interval + offset.x, a.y_interval + offset.y,
              a.z_interval + offset.z);
  ;
}
inline aabb operator+(vec3 const &offset, aabb const &a) { return a + offset; }

#endif // AABB_H