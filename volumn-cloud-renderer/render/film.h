#ifndef FILM_H
#define FILM_H

#include "core/color.h"
#include "core/vec3.h"

#include <cstddef>
#include <ostream>
#include <stdexcept>
#include <vector>

class Film {
public:
  Film(int width, int height)
      : width_(width), height_(height),
        linear_sums_(pixel_count(width, height), color3(0, 0, 0)),
        sample_counts_(pixel_count(width, height), 0) {
    if (width <= 0 || height <= 0)
      throw std::invalid_argument("Film dimensions must be positive");
  }

  int width() const { return width_; }
  int height() const { return height_; }

  void addSample(int x, int y, color3 const &linearL) {
    const std::size_t i = index(x, y);
    linear_sums_[i] += linearL;
    ++sample_counts_[i];
  }

  color3 mean(int x, int y) const {
    const std::size_t i = index(x, y);
    if (sample_counts_[i] == 0)
      return color3(0, 0, 0);
    return linear_sums_[i] * (1.0 / sample_counts_[i]);
  }

  int sampleCount(int x, int y) const { return sample_counts_[index(x, y)]; }

  void writePPM(std::ostream &out) const {
    out << "P3\n" << width_ << " " << height_ << "\n255\n";
    for (int y = 0; y < height_; ++y) {
      for (int x = 0; x < width_; ++x) {
        write_color(out, mean(x, y));
      }
    }
  }

private:
  static std::size_t pixel_count(int width, int height) {
    if (width <= 0 || height <= 0)
      return 0;
    return static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  }

  std::size_t index(int x, int y) const {
    if (x < 0 || x >= width_ || y < 0 || y >= height_)
      throw std::out_of_range("Film pixel coordinates are out of range");
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
           static_cast<std::size_t>(x);
  }

  int width_;
  int height_;
  std::vector<color3> linear_sums_;
  std::vector<int> sample_counts_;
};

#endif // FILM_H
