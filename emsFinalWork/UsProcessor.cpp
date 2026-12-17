#include "UsProcessor.h"

static float median_of(const float* v, uint8_t n) {
    float s[US_MEDIAN_N];
    for (uint8_t i = 0; i < n; ++i) s[i] = v[i];
    for (uint8_t i = 1; i < n; ++i) {           // insercao (n <= 5)
        const float x = s[i];
        int j = i - 1;
        while (j >= 0 && s[j] > x) { s[j + 1] = s[j]; --j; }
        s[j + 1] = x;
    }
    return (n & 1) ? s[n / 2] : 0.5f * (s[n / 2 - 1] + s[n / 2]);
}

static void clear_all(UsProcessor* p) {
    p->med_count = p->med_head = 0;
    p->hist_count = p->hist_head = 0;
    p->any_valid = false;
    p->dist_valid = false;
    p->speed_valid = false;
    p->speed_m_s = 0.0f;
}

void UsProcessor_init(UsProcessor* p) {
    clear_all(p);
    p->last_valid_ms = 0;
    p->dist_filt_m = 0.0f;
}

static void fit_speed(UsProcessor* p, uint32_t t_now) {
    // minimos quadrados sobre os pontos dentro da janela; tempos relativos a t_now (s)
    float st = 0, sd = 0, stt = 0, std_ = 0;
    int n = 0;
    for (uint8_t i = 0; i < p->hist_count; ++i) {
        const uint32_t age = t_now - p->hist_t[i];
        if (age > US_FIT_WINDOW_MS) continue;
        const float t = -(float)age * 1e-3f;
        const float d = p->hist_d[i];
        st += t; sd += d; stt += t * t; std_ += t * d;
        ++n;
    }
    if (n < US_FIT_MIN_POINTS) { p->speed_valid = false; p->speed_m_s = 0.0f; return; }
    const float den = n * stt - st * st;
    if (den < 1e-9f) { p->speed_valid = false; p->speed_m_s = 0.0f; return; }
    p->speed_m_s = (n * std_ - st * sd) / den;
    p->speed_valid = true;
}

void UsProcessor_push(UsProcessor* p, uint32_t t_ms, bool valid, float dist_m) {
    if (!valid) { UsProcessor_tick(p, t_ms); return; }

    // Depois de um buraco grande, recomecar (nao ajustar uma recta por cima da falha).
    if (p->any_valid && (t_ms - p->last_valid_ms) > US_STALE_MS) clear_all(p);

    p->med_buf[p->med_head] = dist_m;
    p->med_head = (uint8_t)((p->med_head + 1) % US_MEDIAN_N);
    if (p->med_count < US_MEDIAN_N) ++p->med_count;

    p->dist_filt_m = median_of(p->med_buf, p->med_count);
    p->dist_valid = true;
    p->any_valid = true;
    p->last_valid_ms = t_ms;

    p->hist_d[p->hist_head] = p->dist_filt_m;
    p->hist_t[p->hist_head] = t_ms;
    p->hist_head = (uint8_t)((p->hist_head + 1) % US_HIST_MAX);
    if (p->hist_count < US_HIST_MAX) ++p->hist_count;

    fit_speed(p, t_ms);
}

void UsProcessor_tick(UsProcessor* p, uint32_t now_ms) {
    if (p->any_valid && (now_ms - p->last_valid_ms) > US_STALE_MS) clear_all(p);
}
