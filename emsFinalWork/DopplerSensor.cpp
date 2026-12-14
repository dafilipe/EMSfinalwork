#include "DopplerSensor.h"
#include <math.h>

#define N DOPPLER_WINDOW_SIZE

// Buffers estaticos (fora da stack) e tabelas calculadas uma so vez
static float hann[N], tw_re[N / 2], tw_im[N / 2], re[N], im[N];

static void build_tables(void) {
    for (int n = 0; n < N; ++n)
        hann[n] = 0.5f - 0.5f * cosf(6.2831853f * n / (N - 1));
    for (int k = 0; k < N / 2; ++k) {
        tw_re[k] = cosf(6.2831853f * k / N);
        tw_im[k] = -sinf(6.2831853f * k / N);
    }
}

// FFT radix-2 in-place
static void fft(void) {
    for (int i = 1, j = 0; i < N; ++i) {
        int bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int len = 2; len <= N; len <<= 1) {
        const int step = N / len;
        for (int i = 0; i < N; i += len) {
            for (int k = 0; k < len / 2; ++k) {
                const int a = i + k, b = a + len / 2;
                const float wr = tw_re[k * step], wi = tw_im[k * step];
                const float tr = re[b] * wr - im[b] * wi;
                const float ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr;        im[a] += ti;
            }
        }
    }
}

static float power(int k) { return re[k] * re[k] + im[k] * im[k]; }

static void estimate(DopplerSensor* d) {
    float mean = 0.0f;
    for (int n = 0; n < N; ++n) mean += d->samples[n];
    mean /= N;

    // write_index aponta para a amostra mais antiga
    for (int n = 0; n < N; ++n) {
        re[n] = (d->samples[(d->write_index + n) % N] - mean) * hann[n];
        im[n] = 0.0f;
    }
    fft();

    const int first = (int)ceilf(DOPPLER_MIN_HZ * N / DOPPLER_FS_HZ);
    const int last  = (int)floorf(DOPPLER_MAX_HZ * N / DOPPLER_FS_HZ);
    int best = first;
    float sum = 0.0f;
    for (int k = first; k <= last; ++k) {
        sum += power(k);
        if (power(k) > power(best)) best = k;
    }

    // Interpolacao parabolica do pico
    const float l = power(best - 1), c = power(best), r = power(best + 1);
    const float den = l - 2.0f * c + r;
    float delta = (den < 0.0f) ? 0.5f * (l - r) / den : 0.0f;
    if (delta > 0.5f) delta = 0.5f;
    if (delta < -0.5f) delta = -0.5f;

    d->frequency_hz = (best + delta) * DOPPLER_FS_HZ / N;
    d->speed_m_s = d->frequency_hz *
                   (float)(SPEED_OF_LIGHT_M_S / (2.0 * HB100_CARRIER_HZ));
    // So e valido se o pico sobressair do resto da banda
    d->valid = c > DOPPLER_PEAK_RATIO * sum / (last - first + 1);
}

void DopplerSensor_init(DopplerSensor* d) {
    build_tables();
    for (int i = 0; i < N; ++i) d->samples[i] = 0.0f;
    d->write_index = 0;
    d->samples_collected = 0;
    d->samples_since_estimate = 0;
    d->frequency_hz = 0.0f;
    d->speed_m_s = 0.0f;
    d->valid = false;
}

bool DopplerSensor_update(DopplerSensor* d, float x) {
    d->samples[d->write_index] = x;
    d->write_index = (uint16_t)((d->write_index + 1) % N);

    if (d->samples_collected < N) {
        if (++d->samples_collected < N) return false;
    } else if (++d->samples_since_estimate < DOPPLER_UPDATE_HOP) {
        return false;
    }
    d->samples_since_estimate = 0;
    estimate(d);
    return true;
}

float DopplerSensor_getFrequency(const DopplerSensor* d) { return d->frequency_hz; }
float DopplerSensor_getSpeed(const DopplerSensor* d) { return d->speed_m_s; }
bool DopplerSensor_isValid(const DopplerSensor* d) { return d->valid; }
