#include "scene/scene.h"

#include "geometry/hittable.h"
#include "shading/material.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"

#include <memory>

Scene make_cornell_box_scene() {
  Scene scene;

  auto red = make_shared<lambertian>(color3(.65, .05, .05));
  auto white = make_shared<lambertian>(color3(.73, .73, .73));
  auto green = make_shared<lambertian>(color3(.12, .45, .15));
  auto light = make_shared<diffuse_light>(color3(15, 15, 15));

  scene.world.add(make_shared<quad>(point3(555, 0, 0), vec3(0, 555, 0),
                                    vec3(0, 0, 555), green));
  scene.world.add(make_shared<quad>(point3(0, 0, 0), vec3(0, 555, 0),
                                    vec3(0, 0, 555), red));
  scene.world.add(make_shared<quad>(point3(343, 554, 332), vec3(-130, 0, 0),
                                    vec3(0, 0, -105), light));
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

  auto empty_material = shared_ptr<Material>();
  scene.lights.add(make_shared<quad>(point3(343, 554, 332),
                                     vec3(-130, 0.0, 0.0),
                                     vec3(0.0, 0.0, -105), empty_material));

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
