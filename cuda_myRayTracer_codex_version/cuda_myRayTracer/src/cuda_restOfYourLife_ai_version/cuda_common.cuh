/*
  并行化说明：
  1. 这个头文件把渲染时需要频繁访问的数据改成了可直接拷贝到 GPU 的 POD 结构，
     目的是让每个 CUDA 线程可以独立追踪一个像素，避免 CPU 版 shared_ptr + virtual 的
     间接访问成本。
  2. 这里的向量、光线、材质、几何体和相机参数都提供了内联的 host/device 版本，
     这样同一份数学代码既可以在 CPU 端做场景打包，也可以在 GPU 端做真实渲染。
  3. 性能优化的关键是：连续内存布局、轻量级线程私有随机数、以及尽量减少不必要的
     主机/设备往返。
*/
#pragma once

#include <cuda_runtime.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#ifdef __CUDACC__
#define CUDA_RT_HD __host__ __device__
#else
#define CUDA_RT_HD
#endif

namespace cuda_rest_of_your_life {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kInfinity = 1.0e30f;
constexpr float kHitEpsilon = 1.0e-3f;
constexpr float kAvoidDivideByZero = 1.0e-8f;

CUDA_RT_HD inline float degrees_to_radians(const float degrees) {
  return degrees * kPi / 180.0f;
}

CUDA_RT_HD inline float clamp_float(const float value, const float min_value,
                                    const float max_value) {
  return value < min_value ? min_value
                           : (value > max_value ? max_value : value);
}

struct Vec3 {
  float x;
  float y;
  float z;

  CUDA_RT_HD Vec3() : x(0.0f), y(0.0f), z(0.0f) {}
  CUDA_RT_HD Vec3(const float x_value, const float y_value, const float z_value)
      : x(x_value), y(y_value), z(z_value) {}

  CUDA_RT_HD Vec3 operator-() const { return Vec3(-x, -y, -z); }

  CUDA_RT_HD Vec3 &operator+=(const Vec3 &rhs) {
    x += rhs.x;
    y += rhs.y;
    z += rhs.z;
    return *this;
  }

  CUDA_RT_HD Vec3 &operator*=(const float scale) {
    x *= scale;
    y *= scale;
    z *= scale;
    return *this;
  }

  CUDA_RT_HD Vec3 &operator/=(const float scale) {
    return (*this) *= (1.0f / scale);
  }

  CUDA_RT_HD float length_squared() const { return x * x + y * y + z * z; }
  CUDA_RT_HD float length() const { return sqrtf(length_squared()); }
  CUDA_RT_HD bool near_zero() const {
    return fabsf(x) < 1.0e-8f && fabsf(y) < 1.0e-8f && fabsf(z) < 1.0e-8f;
  }
};

using Color = Vec3;
using Point3 = Vec3;

CUDA_RT_HD inline Vec3 operator+(const Vec3 &lhs, const Vec3 &rhs) {
  return Vec3(lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z);
}

CUDA_RT_HD inline Vec3 operator-(const Vec3 &lhs, const Vec3 &rhs) {
  return Vec3(lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z);
}

CUDA_RT_HD inline Vec3 operator*(const Vec3 &lhs, const float scale) {
  return Vec3(lhs.x * scale, lhs.y * scale, lhs.z * scale);
}

CUDA_RT_HD inline Vec3 operator*(const float scale, const Vec3 &rhs) {
  return rhs * scale;
}

CUDA_RT_HD inline Vec3 operator/(const Vec3 &lhs, const float scale) {
  return lhs * (1.0f / scale);
}

CUDA_RT_HD inline float dot(const Vec3 &lhs, const Vec3 &rhs) {
  return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
}

CUDA_RT_HD inline Vec3 cross(const Vec3 &lhs, const Vec3 &rhs) {
  return Vec3(lhs.y * rhs.z - lhs.z * rhs.y, lhs.z * rhs.x - lhs.x * rhs.z,
              lhs.x * rhs.y - lhs.y * rhs.x);
}

CUDA_RT_HD inline Vec3 unit_vector(const Vec3 &value) {
  return value / value.length();
}

CUDA_RT_HD inline Color hadamard(const Color &lhs, const Color &rhs) {
  return Color(lhs.x * rhs.x, lhs.y * rhs.y, lhs.z * rhs.z);
}

CUDA_RT_HD inline Vec3 project(const Vec3 &vector, const Vec3 &onto) {
  return dot(vector, onto) / onto.length_squared() * onto;
}

CUDA_RT_HD inline Vec3 reflect(const Vec3 &incident, const Vec3 &normal) {
  return incident - 2.0f * project(incident, normal);
}

CUDA_RT_HD inline Vec3 refract(const Vec3 &incident, const Vec3 &normal,
                               const float eta_ratio) {
  const Vec3 unit_incident = unit_vector(incident);
  const Vec3 unit_normal = unit_vector(normal);
  const float cos_theta = fminf(-dot(unit_incident, unit_normal), 1.0f);
  const Vec3 perpendicular = eta_ratio * (unit_incident + cos_theta * unit_normal);
  const Vec3 parallel =
      -sqrtf(fabsf(1.0f - perpendicular.length_squared())) * unit_normal;
  return parallel + perpendicular;
}

struct Ray {
  Point3 origin;
  Vec3 direction;
  float time;

  CUDA_RT_HD Ray() : origin(), direction(), time(0.0f) {}
  CUDA_RT_HD Ray(const Point3 &ray_origin, const Vec3 &ray_direction,
                 const float ray_time = 0.0f)
      : origin(ray_origin), direction(ray_direction), time(ray_time) {}

  CUDA_RT_HD Point3 at(const float t) const { return origin + t * direction; }
};

struct RngState {
  std::uint64_t state;
  std::uint64_t increment;

  CUDA_RT_HD RngState(const std::uint64_t seed = 1u,
                      const std::uint64_t sequence = 1u)
      : state(0u), increment((sequence << 1u) | 1u) {
    next_u32();
    state += seed;
    next_u32();
  }

  CUDA_RT_HD std::uint32_t next_u32() {
    const std::uint64_t old_state = state;
    state = old_state * 6364136223846793005ULL + increment;
    const std::uint32_t xorshifted =
        static_cast<std::uint32_t>(((old_state >> 18u) ^ old_state) >> 27u);
    const std::uint32_t rotation = static_cast<std::uint32_t>(old_state >> 59u);
    return (xorshifted >> rotation) | (xorshifted << ((-rotation) & 31));
  }

  CUDA_RT_HD float next_float() {
    return static_cast<float>(next_u32()) * (1.0f / 4294967296.0f);
  }

  CUDA_RT_HD float next_float(const float min_value, const float max_value) {
    return min_value + (max_value - min_value) * next_float();
  }
};

enum class MaterialType : int {
  Lambertian = 0,
  Metal = 1,
  Dielectric = 2,
  DiffuseLight = 3,
  Isotropic = 4,
};

enum class PdfType : int {
  None = 0,
  Cosine = 1,
  Sphere = 2,
};

enum class LightType : int {
  Quad = 0,
  Sphere = 1,
};

struct MaterialData {
  MaterialType type;
  Color albedo;
  Color emission;
  float fuzz;
  float refraction_index;
};

struct SphereData {
  Point3 center_start;
  Point3 center_end;
  float radius;
  int material_index;
};

struct QuadData {
  Point3 p0;
  Vec3 u;
  Vec3 v;
  Vec3 normal;
  Vec3 w;
  float plane_d;
  float area;
  int material_index;
};

struct LightRef {
  LightType type;
  int index;
};

struct CameraConfig {
  float aspect_ratio = 1.0f;
  float v_fov = 90.0f;
  int image_width = 100;
  int samples_per_pixel = 10;
  int max_depth = 10;

  Color background = Color(0.0f, 0.0f, 0.0f);
  Point3 lookfrom = Point3(0.0f, 0.0f, 0.0f);
  Point3 lookat = Point3(0.0f, 0.0f, -1.0f);
  Vec3 up = Vec3(0.0f, 1.0f, 0.0f);

  float focus_distance = 10.0f;
  float defocus_angle = 0.0f;
};

struct CameraData {
  int image_width;
  int image_height;
  int sqrt_spp;
  int max_depth;

  float reciprocal_sqrt_spp;
  float sample_scale;
  float defocus_angle;

  Color background;
  Point3 center;
  Point3 viewport_00;
  Vec3 pixel_delta_u;
  Vec3 pixel_delta_v;
  Vec3 defocus_disk_u;
  Vec3 defocus_disk_v;
};

struct DeviceScene {
  const MaterialData *materials;
  int material_count;
  const QuadData *quads;
  int quad_count;
  const SphereData *spheres;
  int sphere_count;
  const LightRef *lights;
  int light_count;
  Color background;
};

struct HitRecord {
  float t;
  Point3 hit_point;
  Vec3 normal;
  int material_index;
  float u;
  float v;
  bool front_face;
  bool hit;
};

struct ScatterSample {
  Color attenuation;
  Ray skip_pdf_ray;
  PdfType pdf_type;
  bool skip_pdf;
  bool scattered;
};

CUDA_RT_HD inline Point3 interpolate_center(const SphereData &sphere,
                                            const float time) {
  return sphere.center_start + time * (sphere.center_end - sphere.center_start);
}

inline CameraData build_camera_data(const CameraConfig &config) {
  CameraData camera{};
  camera.image_width = config.image_width;
  camera.image_height =
      std::max(1, static_cast<int>(config.image_width / config.aspect_ratio));
  camera.sqrt_spp =
      std::max(1, static_cast<int>(sqrtf(static_cast<float>(config.samples_per_pixel))));
  camera.max_depth = config.max_depth;
  camera.reciprocal_sqrt_spp = 1.0f / static_cast<float>(camera.sqrt_spp);
  camera.sample_scale = 1.0f /
                        static_cast<float>(camera.sqrt_spp * camera.sqrt_spp);
  camera.defocus_angle = config.defocus_angle;
  camera.background = config.background;
  camera.center = config.lookfrom;

  const float theta = degrees_to_radians(config.v_fov);
  const float half_height = tanf(theta / 2.0f) * config.focus_distance;
  const float viewport_height = 2.0f * half_height;
  const float viewport_width = viewport_height *
                               (static_cast<float>(camera.image_width) /
                                static_cast<float>(camera.image_height));

  const Vec3 w = unit_vector(config.lookfrom - config.lookat);
  const Vec3 u = unit_vector(cross(config.up, w));
  const Vec3 v = cross(w, u);

  const Vec3 viewport_u = viewport_width * u;
  const Vec3 viewport_v = -viewport_height * v;
  camera.pixel_delta_u = viewport_u / static_cast<float>(camera.image_width);
  camera.pixel_delta_v = viewport_v / static_cast<float>(camera.image_height);

  const Point3 viewport_upper_left =
      camera.center - config.focus_distance * w - viewport_u / 2.0f -
      viewport_v / 2.0f;
  camera.viewport_00 =
      viewport_upper_left + 0.5f * (camera.pixel_delta_u + camera.pixel_delta_v);

  const float defocus_radius = config.focus_distance *
                               tanf(degrees_to_radians(config.defocus_angle / 2.0f));
  camera.defocus_disk_u = u * defocus_radius;
  camera.defocus_disk_v = v * defocus_radius;

  return camera;
}

} // namespace cuda_rest_of_your_life
