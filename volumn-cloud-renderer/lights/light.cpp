#include "lights/light.h"

#include "geometry/quad.h"
#include "shading/material.h"
#include "sampling/sampling.h"
#include <cmath>
#include <stdexcept>

QuadAreaLight::QuadAreaLight(point3 corner, vec3 u, vec3 v, color3 emission)
    : emission(emission) {
  const double area = crossProduct(u, v).norm();
  if (!(area > 0) || !std::isfinite(area))
    throw std::invalid_argument("Invalid area light");
  surface = std::make_shared<quad>(corner, u, v,
                                   std::make_shared<diffuse_light>(emission));
}

const hittable *QuadAreaLight::emitter() const { return surface.get(); }

LightSample QuadAreaLight::sampleLi(point3 p, Sampler &sampler) const {
  LightSample s;
  const double u = sampler.next1D();
  const double v = sampler.next1D();
  s.endpoint = surface->pointAt(u, v);
  s.endpointNormal = surface->outwardNormal();
  const vec3 delta = s.endpoint - p;
  s.distance = delta.norm();
  if (!(s.distance > 0))
    return s;
  s.wi = delta / s.distance;
  const double cosine = -(s.endpointNormal * s.wi);
  if (cosine <= 0)
    return s; // one-sided emitter
  s.Li = emission;
  s.pdf = delta.norm_square() / (surface->surfaceArea() * cosine);
  return s;
}

double QuadAreaLight::pdfLi(point3 p, vec3 wi) const {
  const double cosine = -(surface->outwardNormal() * wi);
  if (cosine <= 0)
    return 0;
  const double distance = surface->distanceToSurface(p, wi);
  return distance * distance / (surface->surfaceArea() * cosine);
}

DistantLight::DistantLight(vec3 towardSource, color3 intensity)
    : intensity(intensity) {
  const double length = towardSource.norm();
  if (!(length > 0) || !std::isfinite(length))
    throw std::invalid_argument("Invalid direction to distant light");
  direction = towardSource / length;
}

LightSample DistantLight::sampleLi(point3, Sampler &) const {
  LightSample s;
  s.wi = direction;
  s.Li = intensity;
  s.mass = 1;
  return s;
}

LightSample UniformInfiniteLight::sampleLi(point3 p, Sampler &sampler) const {
  LightSample s;
  s.wi = sampleUnitSphere(sampler);
  s.Li = radiance;
  s.pdf = pdfLi(p, s.wi);
  return s;
}
