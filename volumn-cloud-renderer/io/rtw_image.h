#ifndef RTW_STB_IMAGE_H
#define RTW_STB_IMAGE_H

// Disable strict warnings for this header from the Microsoft Visual C++
// compiler.
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif

#define STBI_FAILURE_USERMSG
#include "stb_image.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <utility>

class rtw_image {
public:
  rtw_image() = default;
  rtw_image(rtw_image const &) = delete;
  rtw_image &operator=(rtw_image const &) = delete;
  rtw_image(rtw_image &&) noexcept = default;
  rtw_image &operator=(rtw_image &&) noexcept = default;

  rtw_image(const char *image_filename) {
    // Loads image data from the specified file. If the RTW_IMAGES environment
    // variable is defined, looks only in that directory for the image file. If
    // the image was not found, searches for the specified image file first from
    // the current directory, then in the images/ subdirectory, then the
    // _parent's_ images/ subdirectory, and then _that_ parent, on so on, for
    // six levels up. If the image was not loaded successfully, width() and
    // height() will return 0.

    auto filename = std::string(image_filename);
    auto imagedir = getenv("RTW_IMAGES");

    // Hunt for the image file in some likely locations.
    if (imagedir && load(std::string(imagedir) + "/" + image_filename))
      return;
    if (load(filename))
      return;
    if (load("images/" + filename))
      return;
    if (load("../images/" + filename))
      return;
    if (load("../../images/" + filename))
      return;
    if (load("../../../images/" + filename))
      return;
    if (load("../../../../images/" + filename))
      return;
    if (load("../../../../../images/" + filename))
      return;
    if (load("../../../../../../images/" + filename))
      return;
    if (load("../../images/texture/" + filename))
      return;

    std::cerr << "ERROR: Could not load image file '" << image_filename
              << "'.\n";
  }

  // Decode and convert into temporary owners. A failed reload leaves the
  // previous image intact; stb's linear float buffer is not retained.
  bool load(const std::string &filename) {
    int w, h, channels;
    std::unique_ptr<float, decltype(&stbi_image_free)> pixels(
        stbi_loadf(filename.c_str(), &w, &h, &channels, bytes_per_pixel),
        stbi_image_free);
    if (!pixels || w <= 0 || h <= 0)
      return false;

    const auto maxSize = std::numeric_limits<std::size_t>::max();
    if (static_cast<std::size_t>(w) > maxSize / bytes_per_pixel / h)
      return false;
    const std::size_t size = static_cast<std::size_t>(w) * h * bytes_per_pixel;
    std::unique_ptr<unsigned char[]> bytes(new unsigned char[size]);
    for (std::size_t i = 0; i < size; ++i)
      bytes[i] = float_to_byte(pixels.get()[i]);

    bdata = std::move(bytes);
    image_width = w;
    image_height = h;
    return true;
  }

  int width() const { return bdata ? image_width : 0; }
  int height() const { return bdata ? image_height : 0; }

  const unsigned char *pixel_data(int x, int y) const {
    static const unsigned char magenta[] = {255, 0, 255};
    if (!bdata)
      return magenta;

    x = clamp(x, 0, image_width);
    y = clamp(y, 0, image_height);
    const auto i = static_cast<std::size_t>(y) * image_width + x;
    return bdata.get() + i * bytes_per_pixel;
  }

private:
  static constexpr int bytes_per_pixel = 3;
  std::unique_ptr<unsigned char[]> bdata;
  int image_width = 0;
  int image_height = 0;

  static int clamp(int x, int low, int high) {
    // Return the value clamped to the range [low, high).
    if (x < low)
      return low;
    if (x < high)
      return x;
    return high - 1;
  }

  static unsigned char float_to_byte(float value) {
    if (!(value > 0.0))
      return 0;
    if (1.0 <= value)
      return 255;
    return static_cast<unsigned char>(256.0 * value);
  }
};

// Restore MSVC compiler warnings
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#endif