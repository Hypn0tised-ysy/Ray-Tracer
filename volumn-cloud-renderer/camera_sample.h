#ifndef CAMERA_SAMPLE_H
#define CAMERA_SAMPLE_H

struct CameraSample {
  // filmX and filmY are continuous film coordinates relative to the center of
  // pixel (0, 0); pixel centers are at integer coordinates.
  double filmX = 0.0;
  double filmY = 0.0;
  double lensU = 0.0;
  double lensV = 0.0;
  double time = 0.0;
};

#endif // CAMERA_SAMPLE_H
