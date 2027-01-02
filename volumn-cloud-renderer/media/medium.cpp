#include "media/medium.h"

#include <cmath>
#include <limits>
#include <stdexcept>

Medium::Medium(double sigmaT, color3 albedo) : properties_{sigmaT, albedo} {
  if (!std::isfinite(sigmaT) || sigmaT < 0)
    throw std::invalid_argument("Extinction must be finite and nonnegative");
  for (int c = 0; c < 3; ++c)
    if (!(albedo[c] >= 0 && albedo[c] <= 1))
      throw std::invalid_argument("Medium albedo must be in [0, 1]");
}

MediumSegment::MediumSegment(const Ray &ray, interval range) : t0_(range.min) {
  if (!std::isfinite(t0_) || t0_ < 0 || !(range.max >= t0_))
    throw std::invalid_argument("Invalid forward medium interval");

  // Avoid squaring extreme double components or forming 1/|d| in double:
  // either can overflow even when the segment has an ordinary world length.
  const vec3 &d = ray.getDirection();
  directionLength_ =
      std::hypot(std::hypot(static_cast<long double>(d.x), d.y), d.z);
  if (!(directionLength_ > 0) || !std::isfinite(directionLength_))
    throw std::invalid_argument("Medium ray direction must be finite and nonzero");
  for (int c = 0; c < 3; ++c)
    unitDirection_[c] = static_cast<double>(d[c] / directionLength_);

  origin_ = ray.at(t0_);
  time_ = ray.getTime();
  if (!std::isfinite(origin_.x) || !std::isfinite(origin_.y) ||
      !std::isfinite(origin_.z) || !std::isfinite(time_))
    throw std::invalid_argument("Medium segment origin and time must be finite");

  const long double distance = range.length() * directionLength_;
  if (std::isfinite(range.max) && distance > std::numeric_limits<double>::max())
    throw std::overflow_error("Finite medium segment exceeds world length range");
  length_ = static_cast<double>(distance);
}

double estimateTr(const Medium &medium, const MediumSegment &segment) {
  const double sigmaT = medium.propertiesAt(segment.origin()).sigmaT;
  // Handle vacuum before the infinite endpoint to avoid 0 * infinity.
  if (sigmaT == 0 || segment.length() == 0)
    return 1;
  if (std::isinf(segment.length()))
    return 0;
  return std::exp(-sigmaT * segment.length());
}
