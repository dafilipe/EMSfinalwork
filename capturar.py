"""Grava raw,fir,iir do Pico (RAW_CAPTURE 1) e desenha sinal e espetro.
Uso:  python capturar.py PORTA [segundos] [ficheiro.csv]     ex: python capturar.py COM5 30 andar1.csv
Precisa de: pyserial numpy matplotlib
"""
import sys, time
import numpy as np
import serial
import matplotlib.pyplot as plt

if len(sys.argv) < 2:
    sys.exit(__doc__)
port = sys.argv[1]
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 30
out = sys.argv[3] if len(sys.argv) > 3 else "captura.csv"
FS = 2000

rows = []
with serial.Serial(port, 115200, timeout=1) as s:
    time.sleep(2)
    s.reset_input_buffer()
    s.readline()
    t0 = time.time()
    while time.time() - t0 < secs:
        p = s.readline().decode(errors="ignore").strip().split(",")
        if len(p) == 3:
            try:
                rows.append([float(v) for v in p])
            except ValueError:
                pass
    dur = time.time() - t0

if not rows:
    sys.exit("Sem dados: confirma a porta e RAW_CAPTURE 1.")
d = np.array(rows)
print(f"{len(d)} amostras em {dur:.1f} s -> {len(d)/dur:.0f} amostras/s (esperado ~{FS})")
print(f"ADC: media {d[:,0].mean():.0f}, min {d[:,0].min():.0f}, max {d[:,0].max():.0f}")
t = np.arange(len(d)) / FS
np.savetxt(out, np.column_stack([t, d]), delimiter=",", header="t_s,raw,fir,iir", comments="", fmt="%.4f")

fig, ax = plt.subplots(2, 1, figsize=(10, 7))
for i, n in enumerate(["raw", "fir", "iir"]):
    y = d[:, i] - d[:, i].mean()
    ax[0].plot(t, y, label=n, lw=0.8)
    ax[1].semilogy(np.fft.rfftfreq(len(y), 1 / FS), np.abs(np.fft.rfft(y * np.hanning(len(y)))), label=n, lw=0.8)
ax[0].set(xlabel="t (s)", ylabel="contagens ADC")
ax[1].set(xlabel="f (Hz)", ylabel="|X(f)|", xlim=(0, 500))
for a in ax:
    a.legend(); a.grid(True)
plt.tight_layout()
plt.savefig(out.replace(".csv", ".png"), dpi=150)
plt.show()
