#ifndef MOTIONINDICATOR_H
#define MOTIONINDICATOR_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    float threshold_on;       // RMS threshold to enter MOTION
    float threshold_off;      // RMS threshold to return to NO MOTION
    uint16_t window_samples;  // RMS update interval
    uint16_t count;
    double sum_squares;
    float rms;
    bool motion;
} MotionIndicator;

void MotionIndicator_init(MotionIndicator* m,
                          float threshold_on,
                          float threshold_off,
                          uint16_t window_samples);

// Call once per filtered sample. Returns current motion state.
bool MotionIndicator_update(MotionIndicator* m, float filtered_sample);

float MotionIndicator_getRMS(const MotionIndicator* m);
bool MotionIndicator_isMoving(const MotionIndicator* m);

#endif
