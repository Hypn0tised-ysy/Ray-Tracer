#ifndef SCENE_H
#define SCENE_H

#include "camera/camera.h"
#include "core/color.h"
#include "geometry/hittable_list.h"
#include "render/render_config.h"

struct Scene {
  hittable_list world;
  hittable_list lights;
  color3 background = color3(0, 0, 0);
};

Scene make_cornell_box_scene();
Camera make_cornell_box_camera(RenderConfig const &config);

#endif // SCENE_H
