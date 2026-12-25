#ifndef SCENE_H
#define SCENE_H

#include "camera.h"
#include "color.h"
#include "hittable_list.h"
#include "render_config.h"

struct Scene {
  hittable_list world;
  hittable_list lights;
  color3 background = color3(0, 0, 0);
};

Scene make_cornell_box_scene();
Camera make_cornell_box_camera(RenderConfig const &config);

#endif // SCENE_H
