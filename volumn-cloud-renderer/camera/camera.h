#ifndef CAMERA_H
#define CAMERA_H

#include "camera/camera_sample.h"
#include "core/common.h"
#include "core/ray.h"
#include "core/vec3.h"
#include <cmath>

class Camera {
public:
  double aspect_ratio = 1.0;
  double vFov = 90.0;
  int image_width = 100;

  point3 lookfrom = point3(0, 0, 0);
  point3 lookat = point3(0, 0, -1);
  vec3 up = vec3(0, 1, 0);

  double focus_distance = 10;
  double defocus_angle = 0;

  void initialize() {
    // image
    image_height = int(image_width / aspect_ratio);
    image_height = (image_height < 1) ? 1 : image_height;

    // camera
    center = lookfrom;
    double theta = degrees_to_radians(vFov);
    double height = focus_distance * std::tan(theta / 2);
    double viewport_height = 2 * height;
    double viewport_width =
        viewport_height * (double(image_width) / image_height);

    w = unit_vector(lookfrom - lookat);
    u = unit_vector(crossProduct(up, w));
    v = unit_vector(crossProduct(w, u));

    double defocus_disk_radius =
        focus_distance * std::tan(degrees_to_radians(defocus_angle / 2));
    defocus_disk_u = u * defocus_disk_radius;
    defocus_disk_v = v * defocus_disk_radius;

    // viewport
    vec3 u_viewport = viewport_width * u;
    vec3 v_viewport = -(viewport_height * v);
    pixel_delta_u = u_viewport / image_width;
    pixel_delta_v = v_viewport / image_height;
    point3 viewport_upper_left =
        center - (focus_distance * w) - u_viewport / 2 - v_viewport / 2;
    viewport_00_pixel_position =
        viewport_upper_left + 0.5 * (pixel_delta_u + pixel_delta_v);
  }

  int imageWidth() const { return image_width; }
  int imageHeight() const { return image_height; }

  Ray generateRay(CameraSample const &sample) const {
    point3 sample_pixel_center = viewport_00_pixel_position +
                                 sample.filmX * pixel_delta_u +
                                 sample.filmY * pixel_delta_v;
    vec3 ray_origin =
        defocus_angle <= 0
            ? center
            : center + defocus_disk_u * sample.lensU +
                  defocus_disk_v * sample.lensV;
    vec3 ray_direction = sample_pixel_center - ray_origin;
    return Ray(ray_origin, ray_direction, sample.time);
  }

private:
  int image_height;
  point3 center;
  point3 viewport_00_pixel_position;
  vec3 pixel_delta_u, pixel_delta_v;
  vec3 defocus_disk_u, defocus_disk_v;

  vec3 u, v, w; // w指向观测方向的反方向（右手系），u指向相机右侧，v指向相机上侧
};

#endif // CAMERA_H