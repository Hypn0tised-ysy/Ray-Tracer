/*
  并行化说明：
  1. 这个入口文件保持了 CPU 端原有的场景参数和相机参数，不在这里做逐像素计算。
     CPU 只负责构建 Cornell Box 场景、调用 CUDA 渲染器、并把结果输出为 PPM。
  2. 性能优化点在于最小化主机逻辑：场景构建完成后一次性上传到 GPU，
     剩余的采样、求交、散射和 MIS 全部交给并行 kernel。
*/
#include "renderer.h"
#include "scene_builder.h"

#include <exception>
#include <iostream>
#include <string>

#ifndef CUDA_REST_OF_YOUR_LIFE_PROJECT_ROOT
#define CUDA_REST_OF_YOUR_LIFE_PROJECT_ROOT "."
#endif

int main() {
  try {
    const auto scene = cuda_rest_of_your_life::build_cornell_box_scene();
    const auto camera = cuda_rest_of_your_life::build_cornell_camera();
    const std::string log_path =
        std::string(CUDA_REST_OF_YOUR_LIFE_PROJECT_ROOT) + "/time_consumed.log";

    cuda_rest_of_your_life::render_scene_cuda(scene, camera, std::cout, log_path);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "cuda_restOfYourLife_ai_version failed: " << error.what()
              << std::endl;
    return 1;
  }
}
