#ifndef RENDER_CONFIG_H
#define RENDER_CONFIG_H

#include "sampling/sampler.h"

struct RenderConfig {
  int width = 600;
  int sample_per_pixel = 1000;
  int max_depth = 50;
  unsigned int seed = 1;
  SamplerMode sampler = SamplerMode::Legacy;
};

#endif // RENDER_CONFIG_H
