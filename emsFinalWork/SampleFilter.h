#ifndef SAMPLEFILTER_H
#define SAMPLEFILTER_H

// FIR passa-banda, janela de Kaiser, Fs = 2000 Hz
#define SAMPLEFILTER_TAP_NUM 301

typedef struct {
  float history[2 * SAMPLEFILTER_TAP_NUM];
  unsigned int index;
} SampleFilter;

void SampleFilter_init(SampleFilter* f);
void SampleFilter_put(SampleFilter* f, float input);
float SampleFilter_get(const SampleFilter* f);

#endif
