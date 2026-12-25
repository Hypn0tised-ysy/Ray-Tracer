#include "render/film.h"
#include "integrators/legacy_surface_integrator.h"
#include "render/render.h"
#include "render/render_config.h"
#include "scene/scene.h"

#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <stdexcept>

namespace {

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

bool parse_args(int argc, char **argv, RenderConfig &options) {
  if (argc >= 3 && std::strcmp(argv[argc - 2], "--sampler") == 0) {
    const char *mode = argv[argc - 1];
    if (std::strcmp(mode, "stratified") == 0)
      options.sampler = SamplerMode::Stratified;
    else if (std::strcmp(mode, "legacy") != 0)
      return false;
    argc -= 2;
  }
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
            << " [width [spp [max_depth [seed]]]] [--sampler legacy|stratified]\n"
            << "Defaults: width=600, spp=1000, max_depth=50, seed=1, sampler=legacy\n";
}

} // namespace

void cornell_box(RenderConfig const &config);

int main(int argc, char **argv) {
  RenderConfig options;
  if (!parse_args(argc, argv, options)) {
    print_usage(argv[0]);
    return 1;
  }
  try {
    cornell_box(options);
  } catch (std::bad_alloc const &error) {
    std::cerr << "Error: unable to allocate film for " << options.width << "x"
              << options.width << ": std::bad_alloc (" << error.what() << ")\n";
    return 1;
  } catch (std::length_error const &error) {
    std::cerr << "Error: invalid film capacity for " << options.width << "x"
              << options.width << ": std::length_error (" << error.what()
              << ")\n";
    return 1;
  }
  return 0;
}

void cornell_box(RenderConfig const &config) {
  Scene scene = make_cornell_box_scene();
  Camera camera = make_cornell_box_camera(config);
  Film film(camera.imageWidth(), camera.imageHeight());
  LegacySurfaceIntegrator integrator(config.max_depth);

  render(config, scene, camera, integrator, film);
  film.writePPM(std::cout);
}
