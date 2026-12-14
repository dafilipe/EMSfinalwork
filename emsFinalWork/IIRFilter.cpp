#include "IIRFilter.h"
#include <math.h>

void IIRFilter_init(IIRFilter* f) {
    for (int i = 0; i < IIR_NUM_SECTIONS; ++i) {
        IIRBiquad* q = &f->section[i];
        q->b0 = IIR_SOS[i][0]; q->b1 = IIR_SOS[i][1]; q->b2 = IIR_SOS[i][2];
        q->a1 = IIR_SOS[i][3]; q->a2 = IIR_SOS[i][4];
        q->z1 = q->z2 = 0.0f;
    }
}

// Forma direta II transposta
float IIRBiquad_process(IIRBiquad* q, float x) {
    const float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}

float IIRFilter_process(IIRFilter* f, float x) {
    for (int i = 0; i < IIR_NUM_SECTIONS; ++i) x = IIRBiquad_process(&f->section[i], x);
    return x;
}

void IIRNotch_init(IIRBiquad* q, float f0, float fs, float Q) {
    const float w = 6.2831853f * f0 / fs;
    const float alpha = sinf(w) / (2.0f * Q);
    const float a0 = 1.0f + alpha;
    q->b0 = 1.0f / a0;
    q->b1 = -2.0f * cosf(w) / a0;
    q->b2 = 1.0f / a0;
    q->a1 = q->b1;
    q->a2 = (1.0f - alpha) / a0;
    q->z1 = q->z2 = 0.0f;
}
