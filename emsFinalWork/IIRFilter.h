#ifndef IIRFILTER_H
#define IIRFILTER_H

#include "IIRFilter_coefs.h"

typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} IIRBiquad;

typedef struct {
    IIRBiquad section[IIR_NUM_SECTIONS];
} IIRFilter;

void IIRFilter_init(IIRFilter* f);
float IIRFilter_process(IIRFilter* f, float input);

// Notch opcional (50 ou 100 Hz)
void IIRNotch_init(IIRBiquad* q, float f0, float fs, float Q);
float IIRBiquad_process(IIRBiquad* q, float x);

#endif
