#include "io/rtw_image.h"
#include "test_check.h"

#include <fstream>
#include <type_traits>
#include <utility>

static_assert(!std::is_copy_constructible<rtw_image>::value, "unique owner");
static_assert(!std::is_copy_assignable<rtw_image>::value, "unique owner");
static_assert(std::is_nothrow_move_constructible<rtw_image>::value, "move");
static_assert(std::is_nothrow_move_assignable<rtw_image>::value, "move");

int main() {
  // CTest runs in the build tree; no dependency on repository image assets.
  const char *file = "m2_texture_fixture.ppm";
  std::ofstream(file, std::ios::binary) << "P6\n2 1\n255\n" << "~~~!!!";
  rtw_image image;
  CHECK(image.width() == 0 && image.height() == 0);
  CHECK(image.pixel_data(0, 0)[1] == 0);
  CHECK(image.load(file));
  CHECK(image.width() == 2 && image.height() == 1);
  const auto *before = image.pixel_data(0, 0);
  CHECK(before[0] > image.pixel_data(1, 0)[0]);
  CHECK(before == image.pixel_data(-1, 100));
  CHECK(image.pixel_data(1, 0) == image.pixel_data(2, 0));

  std::ofstream(file, std::ios::binary) << "not an image";
  CHECK(!image.load(file));
  CHECK(image.width() == 2 && image.pixel_data(0, 0) == before);
  rtw_image moved(std::move(image));
  CHECK(image.width() == 0 && image.height() == 0);
  CHECK(moved.pixel_data(0, 0) == before);

  const unsigned char rgb[] = {255, 0, 0, 0, 255, 0};
  std::ofstream out(file, std::ios::binary);
  out << "P6\n1 2\n255\n";
  out.write(reinterpret_cast<const char *>(rgb), sizeof rgb);
  out.close();
  CHECK(out.good());
  CHECK(image.load(file));
  image = std::move(moved);
  CHECK(moved.width() == 0 && image.pixel_data(0, 0) == before);
  for (int i = 0; i < 20; ++i)
    CHECK(image.load(file));
  CHECK(image.width() == 1 && image.height() == 2);
  CHECK(image.pixel_data(0, 0)[0] == 255 && image.pixel_data(0, 0)[1] == 0);
  CHECK(image.pixel_data(0, 1)[0] == 0 && image.pixel_data(0, 1)[1] == 255);
}
