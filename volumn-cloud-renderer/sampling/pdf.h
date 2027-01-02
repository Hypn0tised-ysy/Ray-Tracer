#ifndef PDF_H
#define PDF_H

#include "core/common.h"
#include "geometry/hittable.h"
#include "core/orthonormalbasis.h"
#include "sampling/sampling.h"
#include "core/vec3.h"
#include <cmath>
#include <memory>

class pdf {
public:
  virtual ~pdf() = default;
  virtual double value(vec3 const &direction) const = 0;
  virtual vec3 generate(Sampler &sampler) const = 0;

private:
};

class sphere_pdf : public pdf {
public:
  sphere_pdf() = default;
  double value(vec3 const &direction) const override { return 1 / (4 * PI); }
  vec3 generate(Sampler &sampler) const override {
    return sampleUnitSphere(sampler);
  }

private:
};

class cosine_pdf : public pdf {
public:
  cosine_pdf(vec3 const &w) : uvw(w) {}

  double value(vec3 const &direction) const override {
    auto cosine_theta = dotProduct(unit_vector(direction), uvw.getw());
    return cosine_theta > 0.0 ? cosine_theta / PI : 0.0;
  }

  vec3 generate(Sampler &sampler) const override {
    return uvw.transform(sampleCosineHemisphere(sampler));
  }

private:
  onb uvw;
};

class hittable_pdf : public pdf {
public:
  hittable_pdf(hittable const &objects, point3 const &origin)
      : objects(objects), origin(origin) {}

  double value(vec3 const &direction) const override {
    return objects.pdf_value(origin, direction);
  }

  vec3 generate(Sampler &sampler) const override {
    return objects.random(origin, sampler);
  }

private:
  hittable const &objects;
  point3 origin;
};

class mixture_pdf : public pdf {
public:
  mixture_pdf(std::shared_ptr<pdf> p0, std::shared_ptr<pdf> p1) {
    p[0] = p0;
    p[1] = p1;
  }
  double value(vec3 const &direction) const override {
    return 0.5 * p[0]->value(direction) + 0.5 * p[1]->value(direction);
  }
  vec3 generate(Sampler &sampler) const override {
    if (sampler.next1D() < 0.5)
      return p[0]->generate(sampler);
    else
      return p[1]->generate(sampler);
  }

private:
  shared_ptr<pdf> p[2];
};

#endif // PDF_H