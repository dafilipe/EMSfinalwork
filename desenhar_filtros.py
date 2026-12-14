"""Gera SampleFilter.cpp (FIR) e IIRFilter_coefs.h (IIR) e a figura de comparacao.
Uso:  python desenhar_filtros.py      (precisa de numpy, scipy, matplotlib)
"""
from pathlib import Path
import numpy as np
from scipy import signal
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

FS = 2000.0                       # tem de ser igual ao do firmware
FIR_TAPS, FIR_CUT, KAISER_BETA = 301, (12.5, 280.0), 3.4   # cortes a -6 dB
IIR_ORDER, IIR_CUT = 4, (15.0, 300.0)                      # cortes a -3 dB (8.a ordem total)
OUT = Path(__file__).resolve().parent / "emsFinalWork"

h = signal.firwin(FIR_TAPS, FIR_CUT, pass_zero=False, fs=FS, window=("kaiser", KAISER_BETA))
sos = signal.butter(IIR_ORDER, IIR_CUT, "bandpass", fs=FS, output="sos")

taps = ",\n".join(f"  {v:.9e}f" for v in h)
(OUT / "SampleFilter.cpp").write_text(f'''// Gerado por desenhar_filtros.py - nao editar a mao
#include "SampleFilter.h"

static const float taps[SAMPLEFILTER_TAP_NUM] = {{
{taps}
}};

void SampleFilter_init(SampleFilter* f) {{
  for (int i = 0; i < 2 * SAMPLEFILTER_TAP_NUM; ++i) f->history[i] = 0.0f;
  f->index = 0;
}}

// Cada amostra e guardada duas vezes: a convolucao le sempre um bloco contiguo.
void SampleFilter_put(SampleFilter* f, float input) {{
  f->history[f->index] = input;
  f->history[f->index + SAMPLEFILTER_TAP_NUM] = input;
  if (++f->index == SAMPLEFILTER_TAP_NUM) f->index = 0;
}}

float SampleFilter_get(const SampleFilter* f) {{
  const float* x = &f->history[f->index];
  float acc = 0.0f;
  for (int i = 0; i < SAMPLEFILTER_TAP_NUM; ++i) acc += x[i] * taps[i];  // taps simetricos
  return acc;
}}
''')
(OUT / "SampleFilter.h").write_text(f'''#ifndef SAMPLEFILTER_H
#define SAMPLEFILTER_H

// FIR passa-banda, janela de Kaiser, Fs = {FS:.0f} Hz
#define SAMPLEFILTER_TAP_NUM {FIR_TAPS}

typedef struct {{
  float history[2 * SAMPLEFILTER_TAP_NUM];
  unsigned int index;
}} SampleFilter;

void SampleFilter_init(SampleFilter* f);
void SampleFilter_put(SampleFilter* f, float input);
float SampleFilter_get(const SampleFilter* f);

#endif
''')
rows = ",\n".join("  { " + ", ".join(f"{v:.9e}f" for v in (s[0], s[1], s[2], s[4], s[5])) + " }" for s in sos)
(OUT / "IIRFilter_coefs.h").write_text(f'''// Gerado por desenhar_filtros.py - b0, b1, b2, a1, a2
#define IIR_NUM_SECTIONS {len(sos)}
static const float IIR_SOS[IIR_NUM_SECTIONS][5] = {{
{rows}
}};
''')

f = np.arange(0.5, 1000, 0.25)
Hf = signal.freqz(h, 1, worN=f, fs=FS)[1]
Hi = signal.sosfreqz(sos, worN=f, fs=FS)[1]
fig, ax = plt.subplots(2, 1, figsize=(9, 7), sharex=True)
for H, n in ((Hf, f"FIR {FIR_TAPS} taps"), (Hi, "IIR Butterworth (8.a ordem)")):
    ax[0].plot(f, 20 * np.log10(np.abs(H) + 1e-9), label=n)
ax[0].set(ylim=(-80, 5), ylabel="Ganho (dB)")
ax[0].legend()
for b, a, n in ((h, [1], "FIR"), (*signal.sos2tf(sos), "IIR")):
    w, gd = signal.group_delay((b, a), w=np.arange(15, 300, 1.0), fs=FS)
    ax[1].plot(w, gd / FS * 1000, label=n)
ax[1].set(xlabel="Frequencia (Hz)", ylabel="Atraso de grupo (ms)", xlim=(0, 500))
ax[1].legend()
for a in ax:
    a.grid(True)
fig.tight_layout()
fig.savefig(Path(__file__).resolve().parent / "comparacao_fir_iir.png", dpi=150)
