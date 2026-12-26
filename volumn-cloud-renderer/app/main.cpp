#include "render/film.h"
#include "integrators/legacy_surface_integrator.h"
#include "integrators/surface_path_integrator.h"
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

struct Options {
  RenderConfig config;
  bool nee = false;
  bool sun = false;
};

bool parse_args(int argc, char **argv, Options &args) {
  RenderConfig &options = args.config;
  bool samplerSet = false, integratorSet = false, sceneSet = false;
  while (argc >= 3 && std::strncmp(argv[argc - 2], "--", 2) == 0) {
    const char *flag = argv[argc - 2];
    const char *value = argv[argc - 1];
    if (!samplerSet && std::strcmp(flag, "--sampler") == 0) {
      samplerSet = true;
      if (std::strcmp(value, "stratified") == 0)
        options.sampler = SamplerMode::Stratified;
      else if (std::strcmp(value, "legacy") != 0)
        return false;
    } else if (!integratorSet && std::strcmp(flag, "--integrator") == 0) {
      integratorSet = true;
      args.nee = std::strcmp(value, "nee") == 0;
      if (!args.nee && std::strcmp(value, "legacy") != 0)
        return false;
    } else if (!sceneSet && std::strcmp(flag, "--scene") == 0) {
      sceneSet = true;
      args.sun = std::strcmp(value, "sun") == 0;
      if (!args.sun && std::strcmp(value, "cornell") != 0)
        return false;
    } else {
      return false;
    }
    argc -= 2;
  }
  if (args.sun) {
    if (integratorSet && !args.nee)
      return false; // Legacy cannot sample a directional impulse.
    args.nee = true;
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
            << "  [--integrator legacy|nee] [--scene cornell|sun]\n"
            << "Default: Cornell + Legacy. Sun requires NEE.\n"
            << "Defaults: width=600, spp=1000, max_depth=50, seed=1, sampler=legacy\n";
}

void renderScene(Options const &args, const Camera &camera) {
  const RenderConfig &config = args.config;
  const Scene scene = args.sun ? make_sun_scene() : make_cornell_box_scene();
  Film film(camera.imageWidth(), camera.imageHeight());
  std::clog << "Scene: " << (args.sun ? "sun" : "cornell")
            << ", integrator: " << (args.nee ? "nee" : "legacy") << '\n';
  if (args.nee)
    render(config, scene, camera, SurfacePathIntegrator(config.max_depth), film);
  else
    render(config, scene, camera, LegacySurfaceIntegrator(config.max_depth), film);
  film.writePPM(std::cout);
}

} // namespace

int main(int argc, char **argv) {
  Options args;
  const RenderConfig &options = args.config;
  if (!parse_args(argc, argv, args)) {
    print_usage(argv[0]);
    return 1;
  }
  const Camera camera = args.sun ? make_sun_camera(options)
                                 : make_cornell_box_camera(options);
  const int height = camera.imageHeight();
  try {
    renderScene(args, camera);
  } catch (std::bad_alloc const &error) {
    std::cerr << "Error: unable to allocate film for " << options.width << "x"
              << height << ": std::bad_alloc (" << error.what() << ")\n";
    return 1;
  } catch (std::length_error const &error) {
    std::cerr << "Error: invalid film capacity for " << options.width << "x"
              << height << ": std::length_error (" << error.what()
              << ")\n";
    return 1;
  } catch (const std::exception &error) {
    std::cerr << "Render failed: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
