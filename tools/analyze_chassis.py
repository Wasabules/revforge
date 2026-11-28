#!/usr/bin/env python3
"""Mesure les sons du châssis, rendus ou enregistrés, pour les comparer (docs/modele.md, « Les sons du châssis »).

Usage :
  analyze_chassis.py crissement fichier.wav:début:fin:fmin:fmax [...]
      fondamentale, harmoniques 2f à 4f, saillie de la raie, modulations de fréquence et de niveau (écart type, rythme),
      part des raies face au bruit large, cohérence de phase entre 2f et f (un seul oscillateur, ou des raies indépendantes)
  analyze_chassis.py chocs fichier.wav:début:fin [...]
      gravier : chocs par seconde à plus de 12 dB du fond aigu, leur saillie (médiane, 9e décile), la part de l'énergie
      aiguë qu'ils portent, et le spectre par octave face à 1 kHz
  analyze_chassis.py harmoniques fichier.wav:début:fin:f0 [...]
      vibreur ou bandes rugueuses : le niveau des douze premiers harmoniques de f0 = vitesse / pas, face au premier
  analyze_chassis.py aigus fichier.wav:début:fin [...]
      la bande 8-16 kHz face à 500-2000 Hz : un bruit large ne doit pas devenir un souffle blanc

Un MP3 se convertit d'abord : ffmpeg -i entree.mp3 -ac 1 sortie.wav. Les chiffres décrivent ; ils ne disent pas si un son
est juste, l'écoute tranche. numpy et scipy requis.
"""
import argparse

import numpy as np
import scipy.io.wavfile as wavfile
from scipy.signal import butter, find_peaks, hilbert, sosfiltfilt, welch

OCTAVES = (63, 125, 250, 500, 1000, 2000, 4000, 8000)


def segment(spec, numbers):
    parts = spec.split(":")
    path = parts[0]
    values = [float(v) for v in parts[1:1 + numbers]]
    rate, x = wavfile.read(path)
    x = x.astype(float)
    if x.ndim > 1:
        x = x.mean(axis=1)
    x = x / (np.abs(x).max() + 1e-12)
    t0, t1 = values[0], values[1]
    return path.split("/")[-1], rate, x[int(t0 * rate):int(t1 * rate)], values


def band_sum(f, p, lo, hi):
    m = (f >= lo) & (f < hi)
    return p[m].sum()


def crissement(spec):
    name, rate, x, (t0, t1, lo, hi) = segment(spec, 4)
    f, p = welch(x, rate, nperseg=8192)
    m = (f >= lo) & (f <= hi)
    f0 = f[m][np.argmax(p[m])]
    peak = lambda fc: 10 * np.log10(p[(f > fc * 0.96) & (f < fc * 1.04)].max() + 1e-30)
    harmonics = [peak(h * f0) - peak(f0) for h in (2, 3, 4)]
    prominence = peak(f0) - 10 * np.log10(np.median(p[(f > 300) & (f < 8000)]) + 1e-30)
    # La fondamentale seule : fréquence et niveau instantanés.
    z = hilbert(sosfiltfilt(butter(4, [f0 * 0.9, f0 * 1.1], btype="band", fs=rate, output="sos"), x))
    smooth = butter(2, 40, fs=rate, output="sos")
    inst = sosfiltfilt(smooth, np.diff(np.unwrap(np.angle(z))) * rate / (2 * np.pi))
    env = sosfiltfilt(smooth, np.abs(z))[:len(inst)]
    slow = butter(1, 1.0, fs=rate, output="sos")
    mi, me = inst.mean(), env.mean()
    trend = mi + sosfiltfilt(slow, inst - mi)
    fm = (inst - mi) - sosfiltfilt(slow, inst - mi)
    am = (env - me - sosfiltfilt(slow, env - me)) / me
    cut = int(0.25 * rate)
    fm, am, env, trend = fm[cut:-cut], am[cut:-cut], env[cut:-cut], trend[cut:-cut]
    weight = env ** 2
    fm_std = np.sqrt(np.sum(weight * fm ** 2) / np.sum(weight))
    step = rate // 200
    ff, pf = welch(fm[::step], 200, nperseg=min(256, len(fm[::step])))
    fa, pa = welch(am[::step], 200, nperseg=min(256, len(am[::step])))
    sel = (ff > 1.5) & (ff < 60)
    # Raies et bruit large, entre 300 Hz et 8 kHz.
    near = np.zeros_like(f, dtype=bool)
    for h in range(1, 8):
        near |= np.abs(f - h * f0) < 0.04 * h * f0
    band = (f > 300) & (f < 8000)
    broad_in_lines = np.median(p[band & ~near]) * (band & near).sum()
    lines = 10 * np.log10((p[band & near].sum() - broad_in_lines) / p[band & ~near].sum() + 1e-12)
    # Cohérence 2f/f : un seul oscillateur non linéaire la tient près de 1 ; un témoin décalé de 50 ms la donne au hasard.
    z2 = hilbert(sosfiltfilt(butter(4, [2 * f0 * 0.94, 2 * f0 * 1.06], btype="band", fs=rate, output="sos"), x))
    z1 = hilbert(sosfiltfilt(butter(4, [f0 * 0.94, f0 * 1.06], btype="band", fs=rate, output="sos"), x))
    coherence = np.abs(np.mean(z2 * np.conj(z1 * z1))) / np.mean(np.abs(z2) * np.abs(z1) ** 2)
    lag = int(0.05 * rate)
    witness = np.abs(np.mean(z2[lag:] * np.conj(z1[:-lag] ** 2))) / np.mean(np.abs(z2[lag:]) * np.abs(z1[:-lag]) ** 2)
    print(f"{name[:40]:40s} {t0:5.1f}-{t1:5.1f} s  f0 {f0:6.0f} Hz ({trend[0]:.0f} -> {trend[-1]:.0f})  saillie {prominence:4.1f} dB | "
          f"2f {harmonics[0]:+5.1f} 3f {harmonics[1]:+5.1f} 4f {harmonics[2]:+5.1f} dB | FM {100 * fm_std / f0:.2f} % à {ff[sel][np.argmax(pf[sel])]:.1f} Hz, "
          f"AM {am.std():.2f} à {fa[sel][np.argmax(pa[sel])]:.1f} Hz | raies / bruit {lines:+5.1f} dB | cohérence 2f/f {coherence:.2f} (témoin {witness:.2f})")


def octaves(f, p):
    levels = [10 * np.log10(band_sum(f, p, lo, 2 * lo) + 1e-30) for lo in OCTAVES]
    ref = levels[OCTAVES.index(1000)]
    return " ".join(f"{lo}:{level - ref:+.0f}" for lo, level in zip(OCTAVES, levels))


def chocs(spec):
    name, rate, x, (t0, t1) = segment(spec, 2)
    high = sosfiltfilt(butter(4, 3000, btype="high", fs=rate, output="sos"), x)
    env = np.sqrt(np.clip(sosfiltfilt(butter(2, 1000, fs=rate, output="sos"), high * high), 0, None))
    floor = np.median(env)
    peaks, props = find_peaks(env, height=floor * 4, distance=int(0.002 * rate))
    prominence = 20 * np.log10(props["peak_heights"] / floor) if len(peaks) else np.array([0.0])
    mask = np.zeros(len(high), bool)
    for k in peaks:
        mask[max(0, k - int(0.001 * rate)):k + int(0.003 * rate)] = True
    share = (high[mask] ** 2).sum() / ((high ** 2).sum() + 1e-30)
    f, p = welch(x, rate, nperseg=2048)
    print(f"{name[:40]:40s} {t0:5.1f}-{t1:5.1f} s  {len(peaks) / (t1 - t0):5.1f} chocs/s, saillie {np.median(prominence):4.1f} dB "
          f"(9e décile {np.percentile(prominence, 90):4.1f}), part des aigus dans les chocs {share:.2f} | octaves face à 1 kHz {octaves(f, p)}")


def harmoniques(spec):
    name, rate, x, (t0, t1, f0) = segment(spec, 3)
    f, p = welch(x, rate, nperseg=16384)
    levels = [10 * np.log10(p[(f > h * f0 * 0.97) & (f < h * f0 * 1.03)].max() + 1e-30) for h in range(1, 13)]
    print(f"{name[:40]:40s} {t0:5.1f}-{t1:5.1f} s  f0 {f0:6.1f} Hz | " + " ".join(f"{level - levels[0]:+4.0f}" for level in levels))


def aigus(spec):
    name, rate, x, (t0, t1) = segment(spec, 2)
    f, p = welch(x, rate, nperseg=8192)
    ratio = 10 * np.log10(band_sum(f, p, 8000, 16000) / band_sum(f, p, 500, 2000))
    print(f"{name[:40]:40s} {t0:5.1f}-{t1:5.1f} s  8-16 kHz à {ratio:+.1f} dB de 500-2000 Hz")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mesure", choices=["crissement", "chocs", "harmoniques", "aigus"])
    parser.add_argument("passages", nargs="+")
    args = parser.parse_args()
    measure = {"crissement": crissement, "chocs": chocs, "harmoniques": harmoniques, "aigus": aigus}[args.mesure]
    for spec in args.passages:
        measure(spec)


if __name__ == "__main__":
    main()
