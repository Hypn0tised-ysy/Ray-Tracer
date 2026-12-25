#include "geometry/aabb.h"
#include "core/interval.h"

interval const interval::Empty(+INFINITY_DOUBLE, -INFINITY_DOUBLE);
interval const interval::Universe(-INFINITY_DOUBLE, +INFINITY_DOUBLE);

const aabb aabb::Empty_bbox(interval::Empty, interval::Empty, interval::Empty);
const aabb aabb::Universe_bbox(interval::Universe, interval::Universe,
                               interval::Universe);
