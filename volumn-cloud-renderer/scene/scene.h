#ifndef SCENE_H
#define SCENE_H

#include "camera/camera.h"
#include "core/color.h"
#include "geometry/hittable_list.h"
#include "lights/light.h"
#include "render/render_config.h"
#include <vector>

struct Scene {
  hittable_list world;
  hittable_list lights; // Legacy proposals share the actual emitting quads.
  color3 background = color3(0, 0, 0);

  void addAreaLight(point3 corner, vec3 u, vec3 v, color3 emission);
  void addDistantLight(vec3 towardSource, color3 intensity);
  UniformInfiniteLight environment() const {
    return UniformInfiniteLight(background);
  }
  bool hasDirectLights() const { return !directLights.empty(); }
  LightSample sampleLight(point3 p, Sampler &sampler) const;
  bool coversEmitter(const hittable *primitive) const;

  // Combined geometric visibility and vacuum transmittance: 0 or 1.
  double visibilityTr(point3 p, vec3 normal, const LightSample &light,
                      double time) const;

private:
  std::vector<std::shared_ptr<const Light>> directLights;
};

// Offset along the geometric normal on the outgoing side of the surface.
point3 offsetOrigin(point3 p, vec3 normal, vec3 outgoing);
Scene make_cornell_box_scene();
Camera make_cornell_box_camera(RenderConfig const &config);
Scene make_sun_scene();
Camera make_sun_camera(RenderConfig const &config);

#endif // SCENE_H
