/*
  并行化说明：
  1. 这个接口把 CPU 端和 GPU 端职责明确分开：CPU 只传入场景和相机配置，
     真正的渲染在 renderer.cu 的 CUDA kernel 中完成。
  2. 性能优化点在于把整个帧一次性交给 GPU 处理，减少 CPU 逐像素循环，
     同时把计时与日志写入封装到统一入口，便于比较 CPU/GPU 版本差异。
*/
#pragma once

#include "cuda_common.cuh"
#include "scene_builder.h"

#include <ostream>
#include <string>

namespace cuda_rest_of_your_life {

void render_scene_cuda(const HostSceneData &scene, const CameraConfig &camera,
                       std::ostream &output, const std::string &log_path);

} // namespace cuda_rest_of_your_life

