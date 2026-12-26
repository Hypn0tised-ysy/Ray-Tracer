#include "shading/material.h"
#include "test_check.h"

#include <cmath>
#include <stdexcept>

int main() {
  const vec3 n(0, 0, 1), wo(0, 0, 1);
  const color3 rho(0.8, 0.3, 0.1);
  const BSDF matte = BSDF::diffuse(n, rho);
  Sampler rng(3765);
  CHECK((matte.eval(wo, n) - rho / PI).norm() < 1e-14);
  CHECK(matte.eval(wo, -n).norm() == 0 && matte.pdf(wo, -n) == 0);
  CHECK(matte.pdf(-wo, n) == 0);
  const int count = 100000;
  double cosSum = 0;
  for (int i = 0; i < count; ++i) {
    const BSDFSample s = matte.sample(wo, rng);
    CHECK(!s.isDelta() && s.wi.z > 0 && std::abs(s.wi.norm() - 1) < 1e-12);
    CHECK(std::abs(s.pdf - s.wi.z / PI) < 1e-14);
    CHECK((s.weight - matte.eval(wo, s.wi) * (s.wi.z / s.pdf)).norm() < 1e-12);
    cosSum += s.wi.z;
  }
  // Marginal p(cos theta) = 2 cos theta; mean 2/3, variance 1/18.
  CHECK(std::abs(cosSum / count - 2.0 / 3) < 4 / std::sqrt(18.0 * count));

  const BSDF mirror = BSDF::mirror(n, rho);
  const auto reflected = mirror.sample(vec3(-0.6, 0, 0.8), rng);
  CHECK(reflected.mass == 1 && reflected.pdf == 0);
  CHECK((reflected.wi - vec3(0.6, 0, 0.8)).norm() < 1e-14);
  CHECK((reflected.weight - rho).norm() == 0);
  CHECK(mirror.pdf(wo, n) == 0 && mirror.eval(wo, n).norm() == 0);

  const auto pass = BSDF::glass(n, 1).sample(vec3(1, 0, 1e-12), rng);
  CHECK(pass.mass == 1 && pass.wi.z < 0 && pass.weight.x == 1);
  const BSDF enter = BSDF::glass(n, 1.0 / 1.5);
  const BSDF exit = BSDF::glass(n, 1.5);
  int reflections = 0;
  for (int i = 0; i < count; ++i) {
    const BSDFSample s = enter.sample(wo, rng);
    CHECK(s.isDelta() && s.pdf == 0);
    if (s.wi.z > 0) {
      ++reflections;
      CHECK(std::abs(s.mass - 0.04) < 1e-14 && s.weight.x == 1);
    } else {
      CHECK(std::abs(s.mass - 0.96) < 1e-14);
      CHECK(std::abs(s.weight.x - 1 / 2.25) < 1e-14);
    }
  }
  CHECK(std::abs(reflections - 0.04 * count) < 4 * std::sqrt(0.04 * 0.96 * count));
  const auto tir = exit.sample(vec3(0.8, 0, 0.6), rng);
  CHECK(tir.mass == 1 && tir.wi.z > 0 && tir.weight.x == 1);
  int transmitted = 0;
  for (int i = 0; i < 100; ++i) {
    const auto s = enter.sample(vec3(0.6, 0, 0.8), rng);
    if (s.wi.z < 0) {
      CHECK(std::abs(s.wi.x + 0.4) < 1e-12);
      const auto out = exit.sample(vec3(0.4, 0, std::sqrt(0.84)), rng);
      if (out.wi.z < 0) {
        CHECK(std::abs(out.wi.x + 0.6) < 1e-12);
        CHECK(std::abs(out.weight.x * s.weight.x - 1) < 1e-12);
        ++transmitted;
      }
    }
  }
  CHECK(transmitted > 50);
  try {
    metal(rho, 0.1).bsdf(hit_record());
    CHECK(false);
  } catch (const std::logic_error &) {
  }
  std::cout << "cosine mean=" << cosSum / count
            << " glass normal reflection rate=" << double(reflections) / count << '\n';
}
