"""Teste do HC-SR04: grava o CSV do Pico, mostra estatisticas e desenha distancia e velocidade.

Uso:
  python ultrassons.py PORTA [segundos] [ficheiro.csv] [--ref CM]   (grava e analisa)
  python ultrassons.py --ficheiro ficheiro.csv [--ref CM]           (so analisa)

  --ref CM : distancia real medida com fita metrica, com o alvo parado -> erro medio e desvio padrao
Exemplos:
  python ultrassons.py COM5 20 ref100.csv --ref 100
  python ultrassons.py COM5 30 andar.csv
Precisa de: pyserial numpy matplotlib
"""
import argparse, sys, time
import numpy as np
import matplotlib.pyplot as plt

STATUS = {0: "OK", 1: "sem eco", 2: "timeout", 3: "fora de alcance"}
WIN_S = 0.4      # janela do ajuste linear da velocidade (spec: 0.3-0.5 s)
MEDIAN_N = 5     # mediana deslizante (so sobre amostras validas)


def record(port, secs, out):
    import serial
    rows = []
    with serial.Serial(port, 115200, timeout=1) as s:
        time.sleep(2)
        s.reset_input_buffer()
        t0 = time.time()
        while time.time() - t0 < secs:
            line = s.readline().decode(errors="ignore").strip()
            if not line or line.startswith("#"):
                continue
            p = line.split(",")
            if len(p) == 4:
                try:
                    rows.append([float(v) for v in p])
                except ValueError:
                    pass
    if not rows:
        sys.exit("Sem dados: confirma a porta, o sketch hcsr04_test e que o Monitor Serie do Arduino esta fechado.")
    d = np.array(rows)
    np.savetxt(out, d, delimiter=",", header="time_ms,status,echo_us,distance_cm", comments="",
               fmt=["%.0f", "%d", "%d", "%.2f"])
    return d


def running_median(x, n):
    h = n // 2
    return np.array([np.median(x[max(0, i - h):i + h + 1]) for i in range(len(x))])


def speed_linfit(t, d, win):
    """Velocidade (m/s) = declive do ajuste linear dos ultimos 'win' segundos. + = afasta-se."""
    v = np.full(len(t), np.nan)
    for i in range(len(t)):
        m = (t > t[i] - win) & (t <= t[i])
        if m.sum() >= 4:
            v[i] = np.polyfit(t[m], d[m], 1)[0]
    return v


def analyse(d, ref_cm, out_png):
    t = (d[:, 0] - d[0, 0]) / 1000.0
    st = d[:, 1].astype(int)
    dist = d[:, 3] / 100.0
    ok = st == 0
    dt = np.diff(t)
    print(f"{len(d)} medicoes em {t[-1]:.1f} s -> {len(d)/t[-1]:.1f} Hz (periodo mediano {np.median(dt)*1000:.0f} ms)")
    for k, n in STATUS.items():
        print(f"  {n:16s}: {(st == k).sum():4d} ({100*(st == k).mean():.1f} %)")
    if ok.sum() < 5:
        sys.exit("Quase nenhuma medicao valida: ver ligacoes (secao de problemas).")

    tv, dv = t[ok], dist[ok]
    dm = running_median(dv, MEDIAN_N)
    v_raw = speed_linfit(tv, dv, WIN_S)
    v_med = speed_linfit(tv, dm, WIN_S)
    print(f"distancia valida: media {dv.mean()*100:.1f} cm, min {dv.min()*100:.1f}, max {dv.max()*100:.1f}")
    if ref_cm is not None:
        e = dv * 100 - ref_cm
        print(f"vs referencia {ref_cm:.0f} cm: erro medio {e.mean():+.2f} cm, desvio padrao {e.std():.2f} cm, "
              f"pior caso {np.abs(e).max():.2f} cm")
        print(f"  (com a mediana de {MEDIAN_N}: desvio padrao {(dm*100-ref_cm).std():.2f} cm)")
        print("  Se o erro medio for ~proporcional a distancia, ajusta TEMPERATURE_C no sketch.")
    print(f"velocidade (ajuste {WIN_S} s): ruido RMS sem mediana {np.nanstd(v_raw):.3f} m/s, "
          f"com mediana {np.nanstd(v_med):.3f} m/s")

    fig, ax = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
    ax[0].plot(tv, dv * 100, ".", ms=4, label="valida")
    ax[0].plot(tv, dm * 100, "-", lw=1.2, label=f"mediana {MEDIAN_N}")
    bad = ~ok
    if bad.any():
        ax[0].plot(t[bad], np.zeros(bad.sum()), "rx", label="invalida")
    if ref_cm is not None:
        ax[0].axhline(ref_cm, color="k", ls="--", lw=0.8, label="referencia")
    ax[0].set(ylabel="distancia (cm)")
    ax[1].plot(tv, v_raw, lw=0.8, label="sem mediana")
    ax[1].plot(tv, v_med, lw=1.2, label="com mediana")
    ax[1].axhline(0, color="k", lw=0.5)
    ax[1].set(xlabel="t (s)", ylabel=f"velocidade (m/s), ajuste {WIN_S} s  (+ = afasta)")
    for a in ax:
        a.grid(True)
        a.legend()
    fig.tight_layout()
    fig.savefig(out_png, dpi=150)
    print("figura:", out_png)
    return fig


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", nargs="?")
    ap.add_argument("secs", nargs="?", type=float, default=20)
    ap.add_argument("out", nargs="?", default="ultrassons.csv")
    ap.add_argument("--ficheiro")
    ap.add_argument("--ref", type=float)
    a = ap.parse_args()
    if a.ficheiro:
        d, name = np.loadtxt(a.ficheiro, delimiter=",", skiprows=1), a.ficheiro
    elif a.port:
        d, name = record(a.port, a.secs, a.out), a.out
    else:
        sys.exit(__doc__)
    analyse(d, a.ref, name.replace(".csv", ".png"))
    plt.show()
