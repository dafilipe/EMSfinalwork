#ifndef DOPPLERSENSOR_H
#define DOPPLERSENSOR_H

#include <stdint.h>
#include <stdbool.h>

#define DOPPLER_FS_HZ          2000.0f
#define DOPPLER_WINDOW_SIZE    1024
#define DOPPLER_UPDATE_HOP     256
#define DOPPLER_MIN_HZ         15.0f
#define DOPPLER_PEAK_RATIO     8.0f     // pico/media do espetro; calibrar
#define DOPPLER_MAX_HZ         250.0f
#define HB100_CARRIER_HZ       10.525e9
#define SPEED_OF_LIGHT_M_S     299792458.0

typedef struct {
    float samples[DOPPLER_WINDOW_SIZE];
    uint16_t write_index;
    uint16_t samples_collected;
    uint16_t samples_since_estimate;
    float frequency_hz;
    float speed_m_s;
    bool valid;
} DopplerSensor;

void DopplerSensor_init(DopplerSensor* d);

// Feed one filtered sample. Returns true whenever a new estimate is available.
bool DopplerSensor_update(DopplerSensor* d, float filtered_sample);

float DopplerSensor_getFrequency(const DopplerSensor* d);
float DopplerSensor_getSpeed(const DopplerSensor* d);
bool DopplerSensor_isValid(const DopplerSensor* d);

#endif
