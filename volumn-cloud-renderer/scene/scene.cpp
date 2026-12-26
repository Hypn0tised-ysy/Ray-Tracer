#include "scene/scene.h"

#include "geometry/hittable.h"
#include "shading/material.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>

void Scene::addAreaLight(point3 corner, vec3 u, vec3 v, color3 emission) {
  auto light = make_shared<QuadAreaLight>(corner, u, v, emission);
  world.add(light->shape());
  lights.add(light->shape());
  directLights.push_back(light);
}

void Scene::addDistantLight(vec3 towardSource, color3 intensity) {
  directLights.push_back(make_shared<DistantLight>(towardSource, intensity));
}

LightSample Scene::sampleLight(point3 p, Sampler &sampler) const {
  if (directLights.empty())
    return LightSample();
  if (directLights.size() > UINT32_MAX)
    throw std::length_error("Too many lights");
  const auto count = static_cast<std::uint32_t>(directLights.size());
  const auto index = count == 1 ? 0 : sampler.nextIndex(count);
  LightSample sample = directLights[index]->sampleLi(p, sampler);
  sample.selectionPMF = 1.0 / count;
  return sample;
}

bool Scene::coversEmitter(const hittable *primitive) const {
  if (!primitive)
    return false;
  for (const auto &light : directLights)
    if (light->emitter() == primitive)
      return true;
  return false;
}

point3 offsetOrigin(point3 p, vec3 normal, vec3 outgoing) {
  // Scale a small world-space roundoff allowance with position, not ray t.
  const double scale = std::max({1.0, std::abs(p.x), std::abs(p.y), std::abs(p.z)});
  const double eps = 128 * std::numeric_limits<double>::epsilon() * scale;
  return p + (normal * outgoing >= 0 ? eps : -eps) * normal;
}

double Scene::visibilityTr(point3 p, vec3 normal, const LightSample &light,
                           double time) const {
  const point3 start = offsetOrigin(p, normal, light.wi);
  vec3 wi = light.wi;
  double limit = Infinity_double;
  if (std::isfinite(light.distance)) {
    // Recompute the segment after offsetting BOTH ends. Exclude the target
    // itself even for quads whose intersection interval includes endpoints.
    const point3 end = offsetOrigin(light.endpoint, light.endpointNormal, -wi);
    const vec3 delta = end - start;
    if (delta * wi <= 0)
      return 0;
    const double length = delta.norm();
    wi = delta / length;
    limit = std::nextafter(length, 0.0);
  }
  hit_record hit;
  return world.hit(Ray(start, wi, time), interval(0, limit), hit) ? 0 : 1;
}

Scene make_cornell_box_scene() {
  Scene scene;

  auto red = make_shared<lambertian>(color3(.65, .05, .05));
  auto white = make_shared<lambertian>(color3(.73, .73, .73));
  auto green = make_shared<lambertian>(color3(.12, .45, .15));

  scene.world.add(make_shared<quad>(point3(555, 0, 0), vec3(0, 555, 0),
                                    vec3(0, 0, 555), green));
  scene.world.add(make_shared<quad>(point3(0, 0, 0), vec3(0, 555, 0),
                                    vec3(0, 0, 555), red));
  scene.addAreaLight(point3(343, 554, 332), vec3(-130, 0, 0),
                     vec3(0, 0, -105), color3(15, 15, 15));
  scene.world.add(make_shared<quad>(point3(0, 0, 0), vec3(555, 0, 0),
                                    vec3(0, 0, 555), white));
  scene.world.add(make_shared<quad>(point3(555, 555, 555), vec3(-555, 0, 0),
                                    vec3(0, 0, -555), white));
  scene.world.add(make_shared<quad>(point3(0, 0, 555), vec3(555, 0, 0),
                                    vec3(0, 555, 0), white));

  shared_ptr<hittable> box1 =
      box(point3(0.0, 0.0, 0.0), point3(165, 330, 165), white);
  box1 = make_shared<rotate_y>(box1, 15);
  box1 = make_shared<translate>(box1, vec3(265, 0, 295));
  scene.world.add(box1);

  auto glass = make_shared<dielectric>(1.5);
  scene.world.add(make_shared<sphere>(point3(190, 90, 190), 90, glass));

  scene.background = color3(0, 0, 0);
  return scene;
}

Camera make_cornell_box_camera(RenderConfig const &config) {
  Camera camera;
  camera.aspect_ratio = 1.0;
  camera.image_width = config.width;
  camera.vFov = 40;
  camera.lookfrom = point3(278, 278, -800);
  camera.lookat = point3(278, 278, 0);
  camera.up = vec3(0, 1, 0);
  camera.defocus_angle = 0;
  camera.initialize();
  return camera;
}

// Sun + constant sky: both lit and shadowed ground, diffuse and Delta paths.
Scene make_sun_scene() {
  Scene scene;
  scene.background = color3(0.30, 0.45, 0.70);
  scene.addDistantLight(vec3(-1.3, 1.7, 0.8), color3(3.5, 3.1, 2.6));
  auto sand = make_shared<lambertian>(color3(0.72, 0.65, 0.55));
  auto clay = make_shared<lambertian>(color3(0.79, 0.19, 0.075));
  auto teal = make_shared<lambertian>(color3(0.035, 0.37, 0.40));
  auto silver = make_shared<metal>(color3(0.95, 0.96, 0.98), 0.0);
  scene.world.add(make_shared<quad>(point3(-800, 0, 800), vec3(1600, 0, 0),
                                    vec3(0, 0, -1600), sand));
  scene.world.add(make_shared<sphere>(point3(-1.65, 0.85, 0.4), 0.85, clay));
  scene.world.add(make_shared<sphere>(point3(0.2, 0.6, 1.45), 0.6, silver));
  auto block = box(point3(-0.85, 0, -0.85), point3(0.85, 2.4, 0.85), teal);
  scene.world.add(make_shared<translate>(make_shared<rotate_y>(block, -22),
                                        vec3(0.95, 0, -0.9)));
  return scene;
}

Camera make_sun_camera(RenderConfig const &config) {
  Camera camera;
  camera.image_width = config.width;
  camera.aspect_ratio = 1.5;
  camera.vFov = 31;
  camera.lookfrom = point3(3.6, 3.9, 8.8);
  camera.lookat = point3(0.28, 0.96, 0);
  camera.initialize();
  return camera;
}
