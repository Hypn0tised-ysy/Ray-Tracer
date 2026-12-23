#include "bvh.h"
#include "camera.h"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>

#include "color.h"
#include "common.h"
#include "constant_medium.h"
#include "hittable.h"
#include "hittable_list.h"
#include "material.h"
#include "quad.h"
#include "sphere.h"
#include "texture.h"
#include "vec3.h"

namespace {

struct RenderOptions {
  int width = 600;
  int sample_per_pixel = 1000;
  int max_depth = 50;
  unsigned int seed = 1;
};

bool parse_positive_int(const char *text, int &value) {
  if (text == nullptr || *text == '\0')
    return false;
  for (const char *cursor = text; *cursor != '\0'; ++cursor) {
    if (!std::isdigit(static_cast<unsigned char>(*cursor)))
      return false;
  }

  errno = 0;
  char *end = nullptr;
  long parsed = std::strtol(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || parsed <= 0 ||
      parsed > INT_MAX)
    return false;
  value = static_cast<int>(parsed);
  return true;
}

bool parse_seed(const char *text, unsigned int &value) {
  if (text == nullptr || *text == '\0')
    return false;
  for (const char *cursor = text; *cursor != '\0'; ++cursor) {
    if (!std::isdigit(static_cast<unsigned char>(*cursor)))
      return false;
  }

  errno = 0;
  char *end = nullptr;
  unsigned long parsed = std::strtoul(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || parsed > UINT_MAX)
    return false;
  value = static_cast<unsigned int>(parsed);
  return true;
}

bool parse_args(int argc, char **argv, RenderOptions &options) {
  if (argc > 5)
    return false;
  if (argc >= 2 && !parse_positive_int(argv[1], options.width))
    return false;
  if (argc >= 3 &&
      !parse_positive_int(argv[2], options.sample_per_pixel))
    return false;
  if (argc >= 4 && !parse_positive_int(argv[3], options.max_depth))
    return false;
  if (argc >= 5 && !parse_seed(argv[4], options.seed))
    return false;
  return true;
}

void print_usage(const char *program) {
  std::cerr << "Usage: " << program
            << " [width [spp [max_depth [seed]]]]\n"
            << "Defaults: width=600, spp=1000, max_depth=50, seed=1\n";
}

} // namespace

void cornell_box(RenderOptions const &options);

int main(int argc, char **argv) {
  RenderOptions options;
  if (!parse_args(argc, argv, options)) {
    print_usage(argv[0]);
    return 1;
  }
  cornell_box(options);
  return 0;
}

void cornell_box(RenderOptions const &options) {
  hittable_list world;

  auto red = make_shared<lambertian>(color3(.65, .05, .05));
  auto white = make_shared<lambertian>(color3(.73, .73, .73));
  auto green = make_shared<lambertian>(color3(.12, .45, .15));
  auto light = make_shared<diffuse_light>(color3(15, 15, 15));

  world.add(make_shared<quad>(point3(555, 0, 0), vec3(0, 555, 0),
                              vec3(0, 0, 555), green));
  world.add(make_shared<quad>(point3(0, 0, 0), vec3(0, 555, 0), vec3(0, 0, 555),
                              red));
  world.add(make_shared<quad>(point3(343, 554, 332), vec3(-130, 0, 0),
                              vec3(0, 0, -105), light));
  world.add(make_shared<quad>(point3(0, 0, 0), vec3(555, 0, 0), vec3(0, 0, 555),
                              white));
  world.add(make_shared<quad>(point3(555, 555, 555), vec3(-555, 0, 0),
                              vec3(0, 0, -555), white));
  world.add(make_shared<quad>(point3(0, 0, 555), vec3(555, 0, 0),
                              vec3(0, 555, 0), white));

  shared_ptr<hittable> box1 =
      box(point3(0.0, 0.0, 0.0), point3(165, 330, 165), white);
  box1 = make_shared<rotate_y>(box1, 15);
  box1 = make_shared<translate>(box1, vec3(265, 0, 295));
  world.add(box1);

  auto glass = make_shared<dielectric>(1.5);
  world.add(make_shared<sphere>(point3(190, 90, 190), 90, glass));

  // light sources
  auto empty_material = shared_ptr<Material>();
  hittable_list lights;
  lights.add(make_shared<quad>(point3(343, 554, 332), vec3(-130, 0.0, 0.0),
                               vec3(0.0, 0.0, -105), empty_material));

  Camera camera;

  camera.aspect_ratio = 1.0;
  camera.image_width = options.width;
  camera.sample_per_pixel = options.sample_per_pixel;
  camera.max_depth = options.max_depth;
  camera.background = color3(0, 0, 0);

  camera.vFov = 40;
  camera.lookfrom = point3(278, 278, -800);
  camera.lookat = point3(278, 278, 0);
  camera.up = vec3(0, 1, 0);

  camera.defocus_angle = 0;

  std::srand(options.seed);
  camera.render(world, lights);
}
