#ifndef TEST_CHECK_H
#define TEST_CHECK_H

#include <iostream>

// Keep checks active in Release builds.
#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr "\n";             \
      return 1;                                                                \
    }                                                                          \
  } while (false)

#endif
