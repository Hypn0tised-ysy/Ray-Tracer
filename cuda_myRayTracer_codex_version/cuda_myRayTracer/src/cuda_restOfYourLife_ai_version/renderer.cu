/*
  并行化说明：
  1. 这里把“每个像素的所有采样与 bounce”映射到 CUDA 线程上：一个线程负责一个像素，
     在线程内部完成 stratified sampling、路径追踪、材质散射和 MIS 采样。
  2. 性能优化点：
     - 场景数据使用连续数组，避免 CPU 版 shared_ptr/virtual 带来的随机访存。
     - 使用轻量级 PCG 随机数，让每个线程持有自己的 RNG，避免锁和主机采样。
     - 世界求交只遍历当前 Cornell Box 需要的 quad/sphere，避免不必要的抽象层。
     - 通过 CUDA event + wall clock 同时记录 GPU kernel 时间和整体 render 时间。
*/
#include "renderer.h"

#include <cuda_runtime.h>

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <vector>

namespace cuda_rest_of_your_life {

namespace {

#define CUDA_CHECK(expr)                                                       \
  do {                                                                         \
    const cudaError_t error__ = (expr);                                        \
    if (error__ != cudaSuccess) {                                              \
      throw std::runtime_error(cudaGetErrorString(error__));                   \
    }                                                                          \
  } while (false)

// ============================================================================
// Orthonormal Basis (ONB) - Local coordinate system for sampling
// ============================================================================
// ONB represents an orthonormal basis used for coordinate transformations.
// Typically (w = normal, u/v = tangent directions in surface local coordinates)
struct Onb {
  Vec3 u;  // U-axis (tangent)
  Vec3 v;  // V-axis (tangent)
  Vec3 w;  // W-axis (typically surface normal)
};

// Construct an orthonormal basis from a given normal vector.
// Uses a helper vector to avoid singularities (gimbal lock).
// Result: w=normal, v=perpendicular to w, u=v×w
CUDA_RT_HD inline Onb make_onb(const Vec3 &normal) {
  Onb basis{};
  basis.w = unit_vector(normal);
  // Select a helper vector that is NOT parallel to the normal
  const Vec3 helper =
      fabsf(basis.w.x) < 0.9f ? Vec3(1.0f, 0.0f, 0.0f) : Vec3(0.0f, 1.0f, 0.0f);
  // Generate orthogonal vectors using cross product
  basis.v = unit_vector(cross(basis.w, helper));
  basis.u = cross(basis.w, basis.v);
  return basis;
}

// Transform a vector from local ONB coordinates to world coordinates.
// local = (x, y, z) in the ONB frame → result in world frame
CUDA_RT_HD inline Vec3 transform_local(const Onb &basis, const Vec3 &local) {
  return local.x * basis.u + local.y * basis.v + local.z * basis.w;
}

// ============================================================================
// Random Sampling Helper Functions
// ============================================================================

// Sample a random point inside a unit sphere.
// Uses rejection sampling: keeps re-sampling until the point is within the sphere.
__device__ Vec3 random_in_unit_sphere(RngState &rng) {
  while (true) {
    const Vec3 sample(rng.next_float(-1.0f, 1.0f), rng.next_float(-1.0f, 1.0f),
                      rng.next_float(-1.0f, 1.0f));
    if (sample.length_squared() <= 1.0f) {
      return sample;
    }
  }
}

// Sample a random direction uniformly on the unit sphere surface.
// Generated using rejection sampling within a unit sphere, then normalized.
__device__ Vec3 random_unit_vector(RngState &rng) {
  while (true) {
    const Vec3 sample = random_in_unit_sphere(rng);
    const float length2 = sample.length_squared();
    if (length2 > kAvoidDivideByZero) {
      return sample / sqrtf(length2);
    }
  }
}

// Sample a random point inside a unit disk (2D circle).
// Used for depth-of-field (defocus) sampling in camera.
__device__ Vec3 random_in_unit_disk(RngState &rng) {
  while (true) {
    const Vec3 sample(rng.next_float(-1.0f, 1.0f), rng.next_float(-1.0f, 1.0f),
                      0.0f);
    if (sample.length_squared() <= 1.0f) {
      return sample;
    }
  }
}

// Sample according to cosine distribution over a hemisphere.
// More samples are taken in directions closer to the surface normal.
// This matches Lambertian material's scattering distribution.
__device__ Vec3 random_cosine_direction(RngState &rng) {
  const float r1 = rng.next_float();
  const float r2 = rng.next_float();
  const float phi = 2.0f * kPi * r1;
  const float x = cosf(phi) * sqrtf(r2);
  const float y = sinf(phi) * sqrtf(r2);
  const float z = sqrtf(1.0f - r2);
  return Vec3(x, y, z);
}

// ============================================================================
// Optical Material Functions - Fresnel & Geometry
// ============================================================================

// Schlick's approximation of Fresnel reflectance.
// Calculates the likelihood of reflection vs. refraction at a dielectric interface.
// Uses 5th power polynomial for efficiency. Used in glass/transparent materials.
// cosine: angle between incident ray and surface normal (clamped 0-1)
// eta_ratio: ratio of refractive indices (n1/n2)
__device__ float schlick_reflectance(const float cosine, const float eta_ratio) {
  float r0 = (1.0f - eta_ratio) / (1.0f + eta_ratio);
  r0 *= r0;
  return r0 + (1.0f - r0) * powf(1.0f - cosine, 5.0f);
}

// Determine if the ray is hitting front or back face, and set normal accordingly.
// Ensures the normal points toward the ray origin (against the incident direction).
CUDA_RT_HD inline void set_face_normal(const Ray &ray, const Vec3 &outward_normal,
                                       HitRecord &record) {
  record.front_face = dot(ray.direction, outward_normal) < 0.0f;
  record.normal = record.front_face ? outward_normal : -outward_normal;
}

// ============================================================================
// Ray-Geometry Intersection Tests
// ============================================================================

// Ray-Sphere intersection using quadratic equation.
// Solves: |ray.origin + t*ray.direction - sphere.center|² = radius²
// Returns the closest intersection point within [t_min, t_max] range.
// Also computes texture UV coordinates (spherical mapping).
__device__ bool hit_sphere(const SphereData &sphere, const Ray &ray,
                           const float t_min, const float t_max,
                           HitRecord &record) {
  const Point3 center = interpolate_center(sphere, ray.time);
  const Vec3 center_minus_origin = center - ray.origin;
  const float a = dot(ray.direction, ray.direction);
  const float half_b = dot(ray.direction, center_minus_origin);
  const float c = dot(center_minus_origin, center_minus_origin) -
                  sphere.radius * sphere.radius;
  const float discriminant = half_b * half_b - a * c;
  if (discriminant < 0.0f) {
    return false;
  }

  const float sqrt_discriminant = sqrtf(discriminant);
  float root = (half_b - sqrt_discriminant) / a;
  if (root <= t_min || root >= t_max) {
    root = (half_b + sqrt_discriminant) / a;
    if (root <= t_min || root >= t_max) {
      return false;
    }
  }

  record.hit = true;
  record.t = root;
  record.hit_point = ray.at(root);
  const Vec3 outward_normal = (record.hit_point - center) / sphere.radius;
  set_face_normal(ray, outward_normal, record);
  record.material_index = sphere.material_index;

  // Compute spherical UV coordinates (theta=latitude, phi=longitude)
  const float theta = acosf(-outward_normal.y);
  const float phi = atan2f(-outward_normal.z, outward_normal.x) + kPi;
  record.u = phi / (2.0f * kPi);
  record.v = theta / kPi;
  return true;
}

// Ray-Quad (planar quadrilateral) intersection test.
// Uses plane intersection followed by barycentric coordinate bounds checking.
// A quad is defined by its 4 corners and two edge vectors u, v.
__device__ bool hit_quad(const QuadData &quad, const Ray &ray, const float t_min,
                         const float t_max, HitRecord &record) {
  // Check if ray is parallel to plane (denominator ≈ 0)
  const float denominator = dot(quad.normal, ray.direction);
  if (fabsf(denominator) < 1.0e-8f) {
    return false;
  }

  // Compute intersection parameter t
  const float t = (quad.plane_d - dot(quad.normal, ray.origin)) / denominator;
  if (t < t_min || t > t_max) {
    return false;
  }

  // Check if hit point is within quad bounds using cross products
  const Point3 hit_point = ray.at(t);
  const Vec3 p0_to_hit = hit_point - quad.p0;
  const float alpha = dot(quad.w, cross(p0_to_hit, quad.v));
  const float beta = dot(quad.w, cross(quad.u, p0_to_hit));
  if (alpha < 0.0f || alpha > 1.0f || beta < 0.0f || beta > 1.0f) {
    return false;
  }

  record.hit = true;
  record.t = t;
  record.hit_point = hit_point;
  set_face_normal(ray, quad.normal, record);
  record.material_index = quad.material_index;
  record.u = alpha;  // Texture coordinate along u edge
  record.v = beta;   // Texture coordinate along v edge
  return true;
}

// Find the closest intersection of a ray with the entire world (Cornell Box).
// Tests all quads and spheres, keeping track of the closest hit.
__device__ bool hit_world(const DeviceScene &scene, const Ray &ray,
                          const float t_min, const float t_max,
                          HitRecord &record) {
  HitRecord temp{};
  record.hit = false;
  float closest = t_max;

  for (int i = 0; i < scene.quad_count; ++i) {
    if (hit_quad(scene.quads[i], ray, t_min, closest, temp)) {
      closest = temp.t;
      record = temp;
    }
  }

  for (int i = 0; i < scene.sphere_count; ++i) {
    if (hit_sphere(scene.spheres[i], ray, t_min, closest, temp)) {
      closest = temp.t;
      record = temp;
    }
  }

  return record.hit;
}

// ============================================================================
// Light Importance Sampling (MIS - Multiple Importance Sampling)
// ============================================================================

// Calculate importance sampling PDF for a specific light source (quad).
// Computes the solid angle probability of sampling direction → light_geometry.
__device__ float quad_pdf_value(const QuadData &quad, const Point3 &origin,
                                const Vec3 &direction) {
  HitRecord record{};
  if (!hit_quad(quad, Ray(origin, direction), kHitEpsilon, kInfinity, record)) {
    return 0.0f;
  }

  const float direction_length = direction.length();
  const float distance_squared = record.t * record.t * direction.length_squared();
  const float cosine = fabsf(dot(record.normal, direction) / direction_length);
  if (cosine < kAvoidDivideByZero) {
    return 0.0f;
  }
  return distance_squared / (cosine * quad.area);
}

// Sample a random point on a quad light source and return unit direction toward it.
__device__ Vec3 quad_random_direction(const QuadData &quad, const Point3 &origin,
                                      RngState &rng) {
  const Point3 random_point =
      quad.p0 + rng.next_float() * quad.u + rng.next_float() * quad.v;
  return unit_vector(random_point - origin);
}

// Calculate importance sampling PDF for a sphere light source.
// Uses solid angle of the sphere as seen from the shading point.
__device__ float sphere_pdf_value(const SphereData &sphere, const Point3 &origin,
                                  const Vec3 &direction) {
  HitRecord record{};
  if (!hit_sphere(sphere, Ray(origin, direction), kHitEpsilon, kInfinity,
                  record)) {
    return 0.0f;
  }

  const float distance_squared =
      (sphere.center_start - origin).length_squared();
  const float cos_theta_max =
      sqrtf(1.0f - sphere.radius * sphere.radius / distance_squared);
  const float solid_angle = 2.0f * kPi * (1.0f - cos_theta_max);
  return 1.0f / solid_angle;
}

// Sample a random direction toward a sphere light source using cone sampling.
// More efficient than uniformly sampling all directions.
__device__ Vec3 sphere_random_direction(const SphereData &sphere,
                                        const Point3 &origin, RngState &rng) {
  const Vec3 direction = sphere.center_start - origin;
  const float distance_squared = direction.length_squared();
  const float r1 = rng.next_float();
  const float r2 = rng.next_float();
  const float z = 1.0f +
                  r2 * (sqrtf(1.0f - sphere.radius * sphere.radius / distance_squared) -
                        1.0f);

  const float phi = 2.0f * kPi * r1;
  const float x = cosf(phi) * sqrtf(1.0f - z * z);
  const float y = sinf(phi) * sqrtf(1.0f - z * z);
  const Onb basis = make_onb(direction);
  return transform_local(basis, Vec3(x, y, z));
}

// Compute the combined PDF of randomly selecting any light and sampling it.
// Averages PDF over all available lights (uniform selection probability).
__device__ float light_pdf_value(const DeviceScene &scene, const Point3 &origin,
                                 const Vec3 &direction) {
  if (scene.light_count == 0) {
    return 0.0f;
  }

  const float weight = 1.0f / static_cast<float>(scene.light_count);
  float sum = 0.0f;
  for (int i = 0; i < scene.light_count; ++i) {
    const LightRef light = scene.lights[i];
    if (light.type == LightType::Quad) {
      sum += weight * quad_pdf_value(scene.quads[light.index], origin, direction);
    } else {
      sum +=
          weight * sphere_pdf_value(scene.spheres[light.index], origin, direction);
    }
  }
  return sum;
}

// Sample a random direction toward one of the light sources.
// Selects a light with equal probability, then samples from that light.
__device__ Vec3 sample_light_direction(const DeviceScene &scene,
                                       const Point3 &origin, RngState &rng) {
  if (scene.light_count == 0) {
    return random_unit_vector(rng);
  }

  const int light_index = min(
      static_cast<int>(rng.next_float() * static_cast<float>(scene.light_count)),
      scene.light_count - 1);
  const LightRef light = scene.lights[light_index];
  if (light.type == LightType::Quad) {
    return quad_random_direction(scene.quads[light.index], origin, rng);
  }
  return sphere_random_direction(scene.spheres[light.index], origin, rng);
}

// PDF for cosine-weighted hemispherical sampling (used by Lambertian materials).
__device__ float cosine_pdf_value(const Vec3 &normal, const Vec3 &direction) {
  const float cosine = dot(unit_vector(direction), unit_vector(normal));
  return cosine > 0.0f ? cosine / kPi : 0.0f;
}

// Sample a random direction according to cosine distribution.
// This matches Lambertian BRDF and reduces variance in rendering.
__device__ Vec3 sample_cosine_pdf(const Vec3 &normal, RngState &rng) {
  const Onb basis = make_onb(normal);
  return transform_local(basis, random_cosine_direction(rng));
}

__device__ Color emitted(const MaterialData &material, const HitRecord &record) {
  if (material.type != MaterialType::DiffuseLight) {
    return Color(0.0f, 0.0f, 0.0f);
  }
  return record.front_face ? material.emission : Color(0.0f, 0.0f, 0.0f);
}

__device__ bool scatter_material(const MaterialData &material, const Ray &ray_in,
                                 const HitRecord &record,
                                 ScatterSample &scatter, RngState &rng) {
  scatter.attenuation = material.albedo;
  scatter.skip_pdf = false;
  scatter.pdf_type = PdfType::None;
  scatter.scattered = false;

  switch (material.type) {
  case MaterialType::Lambertian:
    scatter.attenuation = material.albedo;
    scatter.pdf_type = PdfType::Cosine;
    scatter.scattered = true;
    return true;
  case MaterialType::Metal: {
    Vec3 reflected = unit_vector(reflect(unit_vector(ray_in.direction), record.normal));
    reflected =
        unit_vector(reflected + material.fuzz * random_unit_vector(rng));
    scatter.attenuation = material.albedo;
    scatter.skip_pdf = true;
    scatter.skip_pdf_ray = Ray(record.hit_point, reflected, ray_in.time);
    scatter.scattered = dot(scatter.skip_pdf_ray.direction, record.normal) > 0.0f;
    return scatter.scattered;
  }
  case MaterialType::Dielectric: {
    scatter.attenuation = Color(1.0f, 1.0f, 1.0f);
    scatter.skip_pdf = true;
    scatter.scattered = true;

    const float eta_ratio =
        record.front_face ? 1.0f / material.refraction_index
                          : material.refraction_index;
    const Vec3 unit_direction = unit_vector(ray_in.direction);
    const float cos_theta = fminf(-dot(unit_direction, record.normal), 1.0f);
    const float sin_theta = sqrtf(1.0f - cos_theta * cos_theta);
    const bool total_internal_reflection = eta_ratio * sin_theta > 1.0f;

    Vec3 scattered_direction;
    if (total_internal_reflection ||
        schlick_reflectance(cos_theta, eta_ratio) > rng.next_float()) {
      scattered_direction = reflect(unit_direction, record.normal);
    } else {
      scattered_direction = refract(unit_direction, record.normal, eta_ratio);
    }

    scatter.skip_pdf_ray = Ray(record.hit_point, scattered_direction, ray_in.time);
    return true;
  }
  case MaterialType::DiffuseLight:
    return false;
  case MaterialType::Isotropic:
    scatter.attenuation = material.albedo;
    scatter.pdf_type = PdfType::Sphere;
    scatter.scattered = true;
    return true;
  }

  return false;
}

__device__ float scattering_pdf(const MaterialData &material,
                                const HitRecord &record,
                                const Ray &scattered) {
  switch (material.type) {
  case MaterialType::Lambertian:
    return cosine_pdf_value(record.normal, scattered.direction);
  case MaterialType::Isotropic:
    return 1.0f / (4.0f * kPi);
  default:
    return 0.0f;
  }
}

__device__ Ray sample_camera_ray(const CameraData &camera, const int pixel_x,
                                 const int pixel_y, const int sample_x,
                                 const int sample_y, RngState &rng) {
  const float offset_x =
      (rng.next_float() + static_cast<float>(sample_x)) *
          camera.reciprocal_sqrt_spp -
      0.5f;
  const float offset_y =
      (rng.next_float() + static_cast<float>(sample_y)) *
          camera.reciprocal_sqrt_spp -
      0.5f;

  const Point3 sample_pixel = camera.viewport_00 +
                              (static_cast<float>(pixel_x) + offset_x) *
                                  camera.pixel_delta_u +
                              (static_cast<float>(pixel_y) + offset_y) *
                                  camera.pixel_delta_v;

  Point3 ray_origin = camera.center;
  if (camera.defocus_angle > 0.0f) {
    const Vec3 disk_sample = random_in_unit_disk(rng);
    ray_origin = camera.center + disk_sample.x * camera.defocus_disk_u +
                 disk_sample.y * camera.defocus_disk_v;
  }

  return Ray(ray_origin, sample_pixel - ray_origin, rng.next_float());
}

__device__ Color trace_ray(const Ray &start_ray, const DeviceScene &scene,
                           const CameraData &camera, RngState &rng) {
  Ray ray = start_ray;
  Color throughput(1.0f, 1.0f, 1.0f);
  Color radiance(0.0f, 0.0f, 0.0f);

  for (int depth = 0; depth < camera.max_depth; ++depth) {
    HitRecord record{};
    if (!hit_world(scene, ray, kHitEpsilon, kInfinity, record)) {
      radiance += hadamard(throughput, scene.background);
      break;
    }

    const MaterialData &material = scene.materials[record.material_index];
    radiance += hadamard(throughput, emitted(material, record));

    ScatterSample scatter{};
    if (!scatter_material(material, ray, record, scatter, rng)) {
      break;
    }

    if (scatter.skip_pdf) {
      throughput = hadamard(throughput, scatter.attenuation);
      ray = scatter.skip_pdf_ray;
      continue;
    }

    Vec3 sampled_direction;
    float pdf_value = 0.0f;
    if (scatter.pdf_type == PdfType::Cosine) {
      if (scene.light_count > 0) {
        const Vec3 light_direction =
            sample_light_direction(scene, record.hit_point, rng);
        const Vec3 cosine_direction = sample_cosine_pdf(record.normal, rng);
        const bool choose_light = rng.next_float() < 0.5f;
        sampled_direction = choose_light ? light_direction : cosine_direction;
        pdf_value =
            0.5f * light_pdf_value(scene, record.hit_point, sampled_direction) +
            0.5f * cosine_pdf_value(record.normal, sampled_direction);
      } else {
        sampled_direction = sample_cosine_pdf(record.normal, rng);
        pdf_value = cosine_pdf_value(record.normal, sampled_direction);
      }
    } else if (scatter.pdf_type == PdfType::Sphere) {
      sampled_direction = random_unit_vector(rng);
      pdf_value = 1.0f / (4.0f * kPi);
    } else {
      break;
    }

    if (pdf_value <= 0.0f) {
      break;
    }

    const Ray scattered(record.hit_point, sampled_direction, ray.time);
    const float scatter_pdf_value = scattering_pdf(material, record, scattered);
    if (scatter_pdf_value <= 0.0f) {
      break;
    }

    throughput = hadamard(throughput, scatter.attenuation) *
                 (scatter_pdf_value / pdf_value);
    ray = scattered;
  }

  return radiance;
}

__global__ void render_kernel(const DeviceScene scene, const CameraData camera,
                              Color *framebuffer) {
  const int pixel_x = blockIdx.x * blockDim.x + threadIdx.x;
  const int pixel_y = blockIdx.y * blockDim.y + threadIdx.y;
  if (pixel_x >= camera.image_width || pixel_y >= camera.image_height) {
    return;
  }

  const int pixel_index = pixel_y * camera.image_width + pixel_x;
  RngState rng(0xC0FFEEULL + static_cast<std::uint64_t>(pixel_index),
               0xFACEB00CULL + static_cast<std::uint64_t>(pixel_index) * 2ULL +
                   1ULL);

  Color accumulated(0.0f, 0.0f, 0.0f);
  for (int sample_y = 0; sample_y < camera.sqrt_spp; ++sample_y) {
    for (int sample_x = 0; sample_x < camera.sqrt_spp; ++sample_x) {
      const Ray camera_ray =
          sample_camera_ray(camera, pixel_x, pixel_y, sample_x, sample_y, rng);
      accumulated += trace_ray(camera_ray, scene, camera, rng);
    }
  }

  framebuffer[pixel_index] = accumulated * camera.sample_scale;
}

inline double linear_to_gamma(const double linear_value) {
  return linear_value > 0.0 ? std::sqrt(linear_value) : 0.0;
}

void write_ppm(std::ostream &output, const std::vector<Color> &framebuffer,
               const CameraData &camera) {
  output << "P3\n" << camera.image_width << ' ' << camera.image_height
         << "\n255\n";

  for (int y = 0; y < camera.image_height; ++y) {
    for (int x = 0; x < camera.image_width; ++x) {
      const Color &color = framebuffer[y * camera.image_width + x];
      double r = color.x;
      double g = color.y;
      double b = color.z;

      if (r != r) {
        r = 0.0;
      }
      if (g != g) {
        g = 0.0;
      }
      if (b != b) {
        b = 0.0;
      }

      r = linear_to_gamma(r);
      g = linear_to_gamma(g);
      b = linear_to_gamma(b);

      const int ir = static_cast<int>(
          256.0 * clamp_float(static_cast<float>(r), 0.0f, 0.999f));
      const int ig = static_cast<int>(
          256.0 * clamp_float(static_cast<float>(g), 0.0f, 0.999f));
      const int ib = static_cast<int>(
          256.0 * clamp_float(static_cast<float>(b), 0.0f, 0.999f));
      output << ir << ' ' << ig << ' ' << ib << '\n';
    }
  }
}

std::tm make_local_time(const std::time_t time_value) {
  std::tm local_time{};
#ifdef _WIN32
  localtime_s(&local_time, &time_value);
#else
  localtime_r(&time_value, &local_time);
#endif
  return local_time;
}

void append_time_log(const std::string &log_path, const CameraConfig &config,
                     const CameraData &camera, const double wall_clock_ms,
                     const float kernel_ms,
                     const std::chrono::system_clock::time_point &start_time,
                     const std::chrono::system_clock::time_point &end_time) {
  std::ofstream log_stream(log_path, std::ios::app);
  if (!log_stream) {
    throw std::runtime_error("failed to open time_consumed.log");
  }

  const std::time_t start_timestamp =
      std::chrono::system_clock::to_time_t(start_time);
  const std::time_t end_timestamp =
      std::chrono::system_clock::to_time_t(end_time);
  const std::tm start_tm = make_local_time(start_timestamp);
  const std::tm end_tm = make_local_time(end_timestamp);

  log_stream << "[cuda_restOfYourLife_ai_version]\n";
  log_stream << "start_time: " << std::put_time(&start_tm, "%Y-%m-%d %H:%M:%S")
             << '\n';
  log_stream << "end_time: " << std::put_time(&end_tm, "%Y-%m-%d %H:%M:%S")
             << '\n';
  log_stream << "image_size: " << camera.image_width << "x" << camera.image_height
             << '\n';
  log_stream << "configured_spp: " << config.samples_per_pixel << '\n';
  log_stream << "effective_spp: " << camera.sqrt_spp * camera.sqrt_spp << '\n';
  log_stream << "max_depth: " << config.max_depth << '\n';
  log_stream << "kernel_ms: " << kernel_ms << '\n';
  log_stream << "wall_clock_ms: " << wall_clock_ms << "\n\n";
}

template <typename T> T *upload_buffer(const std::vector<T> &host_buffer) {
  if (host_buffer.empty()) {
    return nullptr;
  }

  T *device_buffer = nullptr;
  CUDA_CHECK(cudaMalloc(&device_buffer, sizeof(T) * host_buffer.size()));
  CUDA_CHECK(cudaMemcpy(device_buffer, host_buffer.data(),
                        sizeof(T) * host_buffer.size(),
                        cudaMemcpyHostToDevice));
  return device_buffer;
}

} // namespace

void render_scene_cuda(const HostSceneData &scene, const CameraConfig &camera_config,
                       std::ostream &output, const std::string &log_path) {
  const CameraData camera = build_camera_data(camera_config);
  const std::size_t pixel_count =
      static_cast<std::size_t>(camera.image_width) * camera.image_height;

  MaterialData *device_materials = nullptr;
  QuadData *device_quads = nullptr;
  SphereData *device_spheres = nullptr;
  LightRef *device_lights = nullptr;
  Color *device_framebuffer = nullptr;
  cudaEvent_t kernel_start = nullptr;
  cudaEvent_t kernel_stop = nullptr;

  const auto wall_clock_begin = std::chrono::steady_clock::now();
  const auto start_stamp = std::chrono::system_clock::now();

  try {
    device_materials = upload_buffer(scene.materials);
    device_quads = upload_buffer(scene.quads);
    device_spheres = upload_buffer(scene.spheres);
    device_lights = upload_buffer(scene.lights);
    CUDA_CHECK(cudaMalloc(&device_framebuffer, sizeof(Color) * pixel_count));

    DeviceScene device_scene{};
    device_scene.materials = device_materials;
    device_scene.material_count = static_cast<int>(scene.materials.size());
    device_scene.quads = device_quads;
    device_scene.quad_count = static_cast<int>(scene.quads.size());
    device_scene.spheres = device_spheres;
    device_scene.sphere_count = static_cast<int>(scene.spheres.size());
    device_scene.lights = device_lights;
    device_scene.light_count = static_cast<int>(scene.lights.size());
    device_scene.background = scene.background;

    CUDA_CHECK(cudaEventCreate(&kernel_start));
    CUDA_CHECK(cudaEventCreate(&kernel_stop));

    const dim3 block(16, 16);
    const dim3 grid((camera.image_width + block.x - 1) / block.x,
                    (camera.image_height + block.y - 1) / block.y);

    CUDA_CHECK(cudaEventRecord(kernel_start));
    render_kernel<<<grid, block>>>(device_scene, camera, device_framebuffer);
    CUDA_CHECK(cudaGetLastError());
    CUDA_CHECK(cudaEventRecord(kernel_stop));
    CUDA_CHECK(cudaEventSynchronize(kernel_stop));

    float kernel_ms = 0.0f;
    CUDA_CHECK(cudaEventElapsedTime(&kernel_ms, kernel_start, kernel_stop));

    std::vector<Color> host_framebuffer(pixel_count);
    CUDA_CHECK(cudaMemcpy(host_framebuffer.data(), device_framebuffer,
                          sizeof(Color) * pixel_count, cudaMemcpyDeviceToHost));

    const auto wall_clock_end = std::chrono::steady_clock::now();
    const auto end_stamp = std::chrono::system_clock::now();
    const double wall_clock_ms =
        std::chrono::duration<double, std::milli>(wall_clock_end - wall_clock_begin)
            .count();

    write_ppm(output, host_framebuffer, camera);
    append_time_log(log_path, camera_config, camera, wall_clock_ms, kernel_ms,
                    start_stamp, end_stamp);

    CUDA_CHECK(cudaEventDestroy(kernel_start));
    CUDA_CHECK(cudaEventDestroy(kernel_stop));
    CUDA_CHECK(cudaFree(device_framebuffer));
    CUDA_CHECK(cudaFree(device_lights));
    CUDA_CHECK(cudaFree(device_spheres));
    CUDA_CHECK(cudaFree(device_quads));
    CUDA_CHECK(cudaFree(device_materials));
  } catch (...) {
    if (kernel_start != nullptr) {
      cudaEventDestroy(kernel_start);
    }
    if (kernel_stop != nullptr) {
      cudaEventDestroy(kernel_stop);
    }
    cudaFree(device_framebuffer);
    cudaFree(device_lights);
    cudaFree(device_spheres);
    cudaFree(device_quads);
    cudaFree(device_materials);
    throw;
  }
}

} // namespace cuda_rest_of_your_life
