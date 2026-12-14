#include "MotionIndicator.h"
#include <math.h>

void MotionIndicator_init(MotionIndicator* m,
                          float threshold_on,
                          float threshold_off,
                          uint16_t window_samples) {
    if (threshold_off > threshold_on) {
        const float tmp = threshold_on;
        threshold_on = threshold_off;
        threshold_off = tmp;
    }

    m->threshold_on = threshold_on;
    m->threshold_off = threshold_off;
    m->window_samples = (window_samples == 0) ? 1 : window_samples;
    m->count = 0;
    m->sum_squares = 0.0;
    m->rms = 0.0f;
    m->motion = false;
}

bool MotionIndicator_update(MotionIndicator* m, float filtered_sample) {
    m->sum_squares += (double)filtered_sample * (double)filtered_sample;
    ++m->count;

    if (m->count >= m->window_samples) {
        m->rms = (float)sqrt(m->sum_squares / (double)m->count);
        m->sum_squares = 0.0;
        m->count = 0;

        // Hysteresis prevents rapid toggling around one threshold.
        if (!m->motion && m->rms >= m->threshold_on) {
            m->motion = true;
        } else if (m->motion && m->rms <= m->threshold_off) {
            m->motion = false;
        }
    }

    return m->motion;
}

float MotionIndicator_getRMS(const MotionIndicator* m) {
    return m->rms;
}

bool MotionIndicator_isMoving(const MotionIndicator* m) {
    return m->motion;
}
