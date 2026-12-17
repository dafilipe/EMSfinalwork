"""Teste do firmware integrado (HB100 + HC-SR04): grava o CSV, verifica o sistema e valida a velocidade.

Uso:
  python testar_integracao.py PORTA [segundos] [ficheiro.csv]   grava (30 s por omissao) e analisa
  python testar_integracao.py --ficheiro ficheiro.csv           so analisa um CSV ja gravado
Exemplos:
  python testar_integracao.py COM5 30 parado.csv      # tudo imovel: verificar ruido e falsos positivos
  python testar_integracao.py COM5 30 corrida1.csv    # pessoa a aproximar-se, parar, afastar-se

Fechar o Monitor Serie do Arduino antes. Precisa de: pyserial numpy matplotlib
"""
import argparse, sys, time
import numpy as np
import matplotlib.pyplot as plt

COLS = ["time_ms", "adc_raw", "fir", "iir", "motion", "rms", "doppler_hz", "radar_speed", "radar_ok",
        "us_status", "us_dist_cm", "us_filt_cm", "us_speed", "us_dist_ok", "us_speed_ok"]
HEADER = ",".join(COLS)
ZONE_CM = (50.0, 250.0)      # zona de sobreposicao dos dois sensores
MAX_LAG_S = 1.0


def record(port, secs, out):
    import serial
    n = 0
    with serial.Serial(port, 115200, timeout=1) as s, open(out, "w") as f:
        time.sleep(2)
        s.reset_input_buffer()
        f.write(HEADER + "\n")
        t0 = last = time.time()
        last_row = None
        while time.time() - t0 < secs:
            line = s.readline().decode(errors="ignore").strip()
            p = line.split(",")
            if len(p) != len(COLS) or p[0] == "time_ms":
                continue
            try:
                [float(v) for v in p]
            except ValueError:
                continue
            f.write(line + "\n")
            n += 1
            last_row = p
            if time.time() - last >= 1:
                last = time.time()
                r = dict(zip(COLS, last_row))
                print(f"{time.time()-t0:5.1f}s  linhas {n:5d}  mov={r['motion']} rms={float(r['rms']):7.1f}  "
                      f"radar={float(r['radar_speed']):.2f} m/s ({r['radar_ok']})  "
                      f"dist={float(r['us_filt_cm']):6.1f} cm  v_us={float(r['us_speed']):+.2f} m/s  st={r['us_status']}")
    if n == 0:
        sys.exit("Sem dados: confirmar porta, sketch emsFinalWork carregado (RAW_CAPTURE 0) e Monitor Serie fechado.")
    return out


def load(path):
    rows = []
    with open(path) as f:
        for line in f:
            p = line.strip().split(",")
            if len(p) != len(COLS) or p[0] == "time_ms" or line.startswith("#"):
                continue
            try:
                rows.append([float(v) for v in p])
            except ValueError:
                pass
    if len(rows) < 20:
        sys.exit("CSV com poucas linhas validas.")
    return {c: np.array(v) for c, v in zip(COLS, np.array(rows).T)}


def longest_run(mask, t):
    best, start = 0.0, None
    for i, m in enumerate(mask):
        if m and start is None:
            start = i
        if (not m or i == len(mask) - 1) and start is not None:
            best = max(best, t[i] - t[start])
            start = None
    return best


def check(name, ok, msg, warn=False):
    tag = "OK    " if ok else ("AVISO " if warn else "FALHA ")
    print(f"  [{tag}] {name}: {msg}")


def speed_validation(t, d):
    """Compara |v_ultrassom| com a velocidade do radar na zona de sobreposicao."""
    zone = (d["us_filt_cm"] >= ZONE_CM[0]) & (d["us_filt_cm"] <= ZONE_CM[1])
    good = (d["radar_ok"] > 0) & (d["us_speed_ok"] > 0) & zone
    print("\nValidacao de velocidade (radar vs ultrassom, zona 0.5-2.5 m)")
    if good.sum() < 20:
        print(f"  So {good.sum()} pontos com radar valido + ultrassom valido na zona: "
              "e preciso movimento (>0.15 m/s) entre 0.5 e 2.5 m.")
        return good, 0
    vr, vu = d["radar_speed"], np.abs(d["us_speed"])
    diff = vr[good] - vu[good]
    print(f"  {good.sum()} pontos ({good.sum()/40:.1f} s)  |  diferenca media {diff.mean():+.3f} m/s, "
          f"RMS {np.sqrt(np.mean(diff**2)):.3f} m/s  |  correlacao {np.corrcoef(vr[good], vu[good])[0,1]:.2f}")

    # Atraso relativo: os dois estimadores tem atrasos diferentes (janelas de 0.5 s e 0.4 s, mediana, FIR).
    tu = np.arange(t[0], t[-1], 0.025)
    r_i = np.interp(tu, t, np.where(d["radar_ok"] > 0, vr, np.nan))
    u_i = np.interp(tu, t, np.where(d["us_speed_ok"] > 0, vu, np.nan))
    z_i = np.interp(tu, t, zone.astype(float)) > 0.5
    r_i[~z_i] = np.nan
    u_i[~z_i] = np.nan
    best = (np.inf, 0)
    for k in range(-int(MAX_LAG_S / 0.025), int(MAX_LAG_S / 0.025) + 1):
        a = r_i[k:] if k >= 0 else r_i[:k]
        b = u_i[:len(u_i) - k] if k >= 0 else u_i[-k:]
        m = ~np.isnan(a) & ~np.isnan(b)
        if m.sum() < 40:
            continue
        e = np.sqrt(np.mean((a[m] - b[m]) ** 2))
        if e < best[0]:
            best = (e, k * 0.025)
    if np.isfinite(best[0]):
        print(f"  Com o melhor alinhamento temporal ({best[1]*1000:+.0f} ms, + = radar atrasado): "
              f"RMS {best[0]:.3f} m/s")
    print("  Fontes de erro a discutir: angulo entre movimento e eixo (radar mede v*cos), taxa do ultrassom "
          "(16 Hz), atrasos dos filtros, micro-Doppler dos bracos.")
    return good, best[1]


def analyse(d, out_png):
    t = (d["time_ms"] - d["time_ms"][0]) / 1000.0
    dur = t[-1]
    print(f"\n{len(t)} linhas em {dur:.1f} s -> {len(t)/dur:.1f} linhas/s (esperado 40)")

    print("\nVerificacoes")
    rate = len(t) / dur
    check("taxa de linhas", 35 <= rate <= 45, f"{rate:.1f}/s")
    raw = d["adc_raw"]
    sat = np.mean((raw < 20) | (raw > 4075)) * 100
    check("ADC", 1500 < raw.mean() < 2600, f"media {raw.mean():.0f} (esperado ~2048), min {raw.min():.0f}, max {raw.max():.0f}", warn=True)
    check("saturacao do AFE", sat < 0.5, f"{sat:.2f} % das amostras nos limites do ADC"
          + ("" if sat < 0.5 else " -> reduzir ganho / afastar o alvo"), warn=True)
    mov = d["motion"].mean() * 100
    print(f"  [INFO  ] radar: MOTION em {mov:.1f} % do tempo; velocidade valida em {d['radar_ok'].mean()*100:.1f} %; "
          f"RMS repouso (percentil 10) {np.percentile(d['rms'], 10):.0f}, movimento (percentil 95) {np.percentile(d['rms'], 95):.0f}")
    still = d["rms"] < np.percentile(d["rms"], 30)
    print(f"  [INFO  ] sugestao de limiares: ON ~ {3*np.median(d['rms'][still]):.0f}, OFF ~ {2*np.median(d['rms'][still]):.0f} "
          "(so fiavel se este CSV incluir um periodo parado)")
    st = d["us_status"].astype(int)
    ok_frac = (d["us_dist_ok"] > 0).mean() * 100
    print(f"  [INFO  ] ultrassom: distancia valida {ok_frac:.1f} % | estados: "
          + ", ".join(f"{n} {(st==k).mean()*100:.0f}%" for k, n in enumerate(["OK", "sem eco", "timeout", "fora alcance"])))
    gap = longest_run(d["us_dist_ok"] == 0, t)
    check("ultrassom", ok_frac > 50, f"maior falha seguida {gap:.1f} s", warn=True)

    good, lag = speed_validation(t, d)

    fig, ax = plt.subplots(2, 2, figsize=(13, 8))
    ax[0, 0].plot(t, d["fir"], lw=0.5, label="FIR")
    ax[0, 0].plot(t, d["iir"], lw=0.5, label="IIR", alpha=0.7)
    ax[0, 0].fill_between(t, ax[0, 0].get_ylim()[0], ax[0, 0].get_ylim()[1], where=d["motion"] > 0, color="g", alpha=0.12, label="MOTION")
    ax[0, 0].set(title="Radar filtrado (amostras a 40 Hz)", xlabel="t (s)", ylabel="contagens")
    ax[0, 1].plot(t, np.where(d["us_dist_ok"] > 0, d["us_filt_cm"], np.nan), label="mediana")
    ax[0, 1].plot(t, np.where(d["us_status"] == 0, d["us_dist_cm"], np.nan), ".", ms=2, label="bruta")
    ax[0, 1].axhspan(*ZONE_CM, color="y", alpha=0.12, label="zona de sobreposicao")
    ax[0, 1].set(title="Distancia", xlabel="t (s)", ylabel="cm")
    ax[1, 0].plot(t, np.where(d["radar_ok"] > 0, d["radar_speed"], np.nan), label="radar |v|")
    ax[1, 0].plot(t, np.where(d["us_speed_ok"] > 0, np.abs(d["us_speed"]), np.nan), label="ultrassom |v|")
    ax[1, 0].plot(t, np.where(d["us_speed_ok"] > 0, d["us_speed"], np.nan), lw=0.6, alpha=0.6, label="ultrassom v (+ afasta)")
    ax[1, 0].plot(t[good], d["radar_speed"][good], "k.", ms=2, label="pontos usados na validacao")
    ax[1, 0].set(title="Velocidades", xlabel="t (s)", ylabel="m/s")
    if good.sum() >= 20:
        ax[1, 1].plot(np.abs(d["us_speed"][good]), d["radar_speed"][good], ".", ms=3)
        m = max(np.abs(d["us_speed"][good]).max(), d["radar_speed"][good].max()) * 1.05
        ax[1, 1].plot([0, m], [0, m], "k--", lw=0.8)
    ax[1, 1].set(title="Radar vs ultrassom (zona de sobreposicao)", xlabel="|v| ultrassom (m/s)", ylabel="|v| radar (m/s)")
    for a in ax.ravel():
        a.grid(True)
        if a.get_legend_handles_labels()[0]:
            a.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(out_png, dpi=150)
    print("\nfigura:", out_png)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", nargs="?")
    ap.add_argument("secs", nargs="?", type=float, default=30)
    ap.add_argument("out", nargs="?", default="corrida.csv")
    ap.add_argument("--ficheiro")
    a = ap.parse_args()
    if a.ficheiro:
        path = a.ficheiro
    elif a.port:
        path = record(a.port, a.secs, a.out)
    else:
        sys.exit(__doc__)
    analyse(load(path), path.replace(".csv", ".png"))
    plt.show()
