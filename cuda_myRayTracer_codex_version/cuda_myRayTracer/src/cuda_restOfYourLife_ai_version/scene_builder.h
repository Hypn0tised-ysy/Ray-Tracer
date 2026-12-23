/*
  并行化说明：
  1. 这个文件保留了 CPU 端“搭场景”的职责，不把场景构建过程放进 kernel。
     这样可以满足“场景参数不变”的要求，同时把真正昂贵的路径追踪计算搬到 GPU。
  2. 性能优化点在于：CPU 端在这里把 Cornell Box 场景预先扁平化成连续数组，
     包括把 box + rotate_y + translate 直接展开成 6 个变换后的 quad，
     从而减少 GPU 侧的对象图遍历和虚函数开销。
*/
#pragma once

#include "cuda_common.cuh"

#include <array>
#include <stdexcept>
#include <utility>
#include <vector>

namespace cuda_rest_of_your_life {

struct HostSceneData {
  std::vector<MaterialData> materials;
  std::vector<QuadData> quads;
  std::vector<SphereData> spheres;
  std::vector<LightRef> lights;
  Color background;
};

inline Point3 rotate_y_point(const Point3 &point, const float cos_theta,
                             const float sin_theta) {
  return Point3(cos_theta * point.x + sin_theta * point.z, point.y,
                -sin_theta * point.x + cos_theta * point.z);
}

inline Vec3 rotate_y_vector(const Vec3 &vector, const float cos_theta,
                            const float sin_theta) {
  return Vec3(cos_theta * vector.x + sin_theta * vector.z, vector.y,
              -sin_theta * vector.x + cos_theta * vector.z);
}

inline QuadData make_quad(const Point3 &p0, const Vec3 &u, const Vec3 &v,
                          const int material_index) {
  const Vec3 n = cross(u, v);
  const float n_dot_n = dot(n, n);
  if (n_dot_n <= kAvoidDivideByZero) {
    throw std::runtime_error("quad edge vectors must not be collinear");
  }

  QuadData quad{};
  quad.p0 = p0;
  quad.u = u;
  quad.v = v;
  quad.normal = unit_vector(n);
  quad.w = n / n_dot_n;
  quad.plane_d = dot(quad.normal, p0);
  quad.area = sqrtf(n_dot_n);
  quad.material_index = material_index;
  return quad;
}

class HostSceneBuilder {
public:
  int add_lambertian(const Color &albedo) {
    MaterialData material{};
    material.type = MaterialType::Lambertian;
    material.albedo = albedo;
    material.emission = Color(0.0f, 0.0f, 0.0f);
    material.fuzz = 0.0f;
    material.refraction_index = 1.0f;
    materials_.push_back(material);
    return static_cast<int>(materials_.size() - 1);
  }

  int add_metal(const Color &albedo, const float fuzz) {
    MaterialData material{};
    material.type = MaterialType::Metal;
    material.albedo = albedo;
    material.emission = Color(0.0f, 0.0f, 0.0f);
    material.fuzz = fuzz;
    material.refraction_index = 1.0f;
    materials_.push_back(material);
    return static_cast<int>(materials_.size() - 1);
  }

  int add_dielectric(const float refraction_index) {
    MaterialData material{};
    material.type = MaterialType::Dielectric;
    material.albedo = Color(1.0f, 1.0f, 1.0f);
    material.emission = Color(0.0f, 0.0f, 0.0f);
    material.fuzz = 0.0f;
    material.refraction_index = refraction_index;
    materials_.push_back(material);
    return static_cast<int>(materials_.size() - 1);
  }

  int add_diffuse_light(const Color &emission) {
    MaterialData material{};
    material.type = MaterialType::DiffuseLight;
    material.albedo = Color(0.0f, 0.0f, 0.0f);
    material.emission = emission;
    material.fuzz = 0.0f;
    material.refraction_index = 1.0f;
    materials_.push_back(material);
    return static_cast<int>(materials_.size() - 1);
  }

  int add_isotropic(const Color &albedo) {
    MaterialData material{};
    material.type = MaterialType::Isotropic;
    material.albedo = albedo;
    material.emission = Color(0.0f, 0.0f, 0.0f);
    material.fuzz = 0.0f;
    material.refraction_index = 1.0f;
    materials_.push_back(material);
    return static_cast<int>(materials_.size() - 1);
  }

  int add_quad(const Point3 &p0, const Vec3 &u, const Vec3 &v,
               const int material_index, const bool add_as_light = false) {
    quads_.push_back(make_quad(p0, u, v, material_index));
    const int quad_index = static_cast<int>(quads_.size() - 1);
    if (add_as_light) {
      lights_.push_back(LightRef{LightType::Quad, quad_index});
    }
    return quad_index;
  }

  int add_sphere(const Point3 &center, const float radius,
                 const int material_index,
                 const Point3 &center_end = Point3(kInfinity, kInfinity,
                                                   kInfinity),
                 const bool add_as_light = false) {
    SphereData sphere{};
    sphere.center_start = center;
    sphere.center_end = (center_end.x == kInfinity) ? center : center_end;
    sphere.radius = radius;
    sphere.material_index = material_index;
    spheres_.push_back(sphere);
    const int sphere_index = static_cast<int>(spheres_.size() - 1);
    if (add_as_light) {
      lights_.push_back(LightRef{LightType::Sphere, sphere_index});
    }
    return sphere_index;
  }

  void add_box(const Point3 &a, const Point3 &b, const int material_index,
               const float y_rotation_degrees = 0.0f,
               const Vec3 &translation = Vec3(0.0f, 0.0f, 0.0f)) {
    const Point3 min_point(std::fmin(a.x, b.x), std::fmin(a.y, b.y),
                           std::fmin(a.z, b.z));
    const Point3 max_point(std::fmax(a.x, b.x), std::fmax(a.y, b.y),
                           std::fmax(a.z, b.z));

    const Vec3 dx(max_point.x - min_point.x, 0.0f, 0.0f);
    const Vec3 dy(0.0f, max_point.y - min_point.y, 0.0f);
    const Vec3 dz(0.0f, 0.0f, max_point.z - min_point.z);

    const std::array<QuadData, 6> local_quads = {
        make_quad(Point3(min_point.x, min_point.y, max_point.z), dx, dy,
                  material_index),
        make_quad(Point3(max_point.x, min_point.y, max_point.z), -dz, dy,
                  material_index),
        make_quad(Point3(max_point.x, min_point.y, min_point.z), -dx, dy,
                  material_index),
        make_quad(Point3(min_point.x, min_point.y, min_point.z), dz, dy,
                  material_index),
        make_quad(Point3(min_point.x, max_point.y, max_point.z), dx, -dz,
                  material_index),
        make_quad(Point3(min_point.x, min_point.y, min_point.z), dx, dz,
                  material_index),
    };

    const float radians = degrees_to_radians(y_rotation_degrees);
    const float cos_theta = cosf(radians);
    const float sin_theta = sinf(radians);

    for (const QuadData &quad : local_quads) {
      const Point3 rotated_p0 = rotate_y_point(quad.p0, cos_theta, sin_theta);
      const Vec3 rotated_u = rotate_y_vector(quad.u, cos_theta, sin_theta);
      const Vec3 rotated_v = rotate_y_vector(quad.v, cos_theta, sin_theta);
      add_quad(rotated_p0 + translation, rotated_u, rotated_v, material_index);
    }
  }

  HostSceneData finish(const Color &background) && {
    HostSceneData scene{};
    scene.materials = std::move(materials_);
    scene.quads = std::move(quads_);
    scene.spheres = std::move(spheres_);
    scene.lights = std::move(lights_);
    scene.background = background;
    return scene;
  }

private:
  std::vector<MaterialData> materials_;
  std::vector<QuadData> quads_;
  std::vector<SphereData> spheres_;
  std::vector<LightRef> lights_;
};

inline HostSceneData build_cornell_box_scene() {
  HostSceneBuilder builder;

  const int red = builder.add_lambertian(Color(0.65f, 0.05f, 0.05f));
  const int white = builder.add_lambertian(Color(0.73f, 0.73f, 0.73f));
  const int green = builder.add_lambertian(Color(0.12f, 0.45f, 0.15f));
  const int light = builder.add_diffuse_light(Color(15.0f, 15.0f, 15.0f));

  builder.add_quad(Point3(555.0f, 0.0f, 0.0f), Vec3(0.0f, 555.0f, 0.0f),
                   Vec3(0.0f, 0.0f, 555.0f), green);
  builder.add_quad(Point3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 555.0f, 0.0f),
                   Vec3(0.0f, 0.0f, 555.0f), red);
  builder.add_quad(Point3(343.0f, 554.0f, 332.0f),
                   Vec3(-130.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, -105.0f),
                   light, true);
  builder.add_quad(Point3(0.0f, 0.0f, 0.0f), Vec3(555.0f, 0.0f, 0.0f),
                   Vec3(0.0f, 0.0f, 555.0f), white);
  builder.add_quad(Point3(555.0f, 555.0f, 555.0f),
                   Vec3(-555.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, -555.0f),
                   white);
  builder.add_quad(Point3(0.0f, 0.0f, 555.0f), Vec3(555.0f, 0.0f, 0.0f),
                   Vec3(0.0f, 555.0f, 0.0f), white);

  builder.add_box(Point3(0.0f, 0.0f, 0.0f), Point3(165.0f, 330.0f, 165.0f),
                  white, 15.0f, Vec3(265.0f, 0.0f, 295.0f));

  const int glass = builder.add_dielectric(1.5f);
  builder.add_sphere(Point3(190.0f, 90.0f, 190.0f), 90.0f, glass);

  return std::move(builder).finish(Color(0.0f, 0.0f, 0.0f));
}

inline CameraConfig build_cornell_camera() {
  CameraConfig camera{};
  camera.aspect_ratio = 1.0f;
  camera.v_fov = 40.0f;
  camera.image_width = 600;
  camera.samples_per_pixel = 1000;
  camera.max_depth = 50;
  camera.background = Color(0.0f, 0.0f, 0.0f);
  camera.lookfrom = Point3(278.0f, 278.0f, -800.0f);
  camera.lookat = Point3(278.0f, 278.0f, 0.0f);
  camera.up = Vec3(0.0f, 1.0f, 0.0f);
  camera.focus_distance = 10.0f;
  camera.defocus_angle = 0.0f;
  return camera;
}

} // namespace cuda_rest_of_your_life
